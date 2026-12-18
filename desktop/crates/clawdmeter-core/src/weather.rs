//! The device's info line: local date, place and current weather.
//!
//! The place comes from the `weather` setting: `auto` (looked up from the
//! computer's public IP), a city name, or `off` (date only). The weather is
//! Open-Meteo's current conditions, which needs no key. Both calls are
//! blocking; the daemon runs them off its loop.

use chrono::{DateTime, Utc};
use serde_json::Value;
use unicode_normalization::UnicodeNormalization;

use crate::oauth::{user_agent, HTTP_TIMEOUT};

const GEO_IP_URL: &str = "https://ipwho.is/";
const GEOCODE_URL: &str = "https://geocoding-api.open-meteo.com/v1/search";
const FORECAST_URL: &str = "https://api.open-meteo.com/v1/forecast";

/// Longest place name the device takes (`loc`).
const PLACE_MAX: usize = 23;

/// The `weather` setting.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub enum Place {
    /// Look the place up from the public IP (default).
    #[default]
    Auto,
    /// No place and no weather; the device still gets the date.
    Off,
    /// A city name, geocoded once.
    City(String),
}

impl Place {
    /// Parse a config value.
    pub fn parse(v: &str) -> Self {
        let v = v.trim();
        match v.to_ascii_lowercase().as_str() {
            "" | "auto" | "on" => Place::Auto,
            "off" | "no" | "false" | "0" => Place::Off,
            _ => Place::City(v.to_owned()),
        }
    }

    /// The config value that parses back to this place.
    pub fn as_config(&self) -> &str {
        match self {
            Place::Auto => "auto",
            Place::Off => "off",
            Place::City(c) => c,
        }
    }
}

/// A resolved position.
#[derive(Debug, Clone, PartialEq)]
pub struct Geo {
    /// Name to show, already ASCII and at most 23 characters.
    pub name: String,
    /// Latitude.
    pub lat: f64,
    /// Longitude.
    pub lon: f64,
}

/// Current conditions for one place, as the device shows them.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Weather {
    /// Place name (ASCII); may be empty.
    pub place: String,
    /// Whole degrees Celsius.
    pub temp_c: i32,
    /// One short word, e.g. "Cloudy".
    pub cond: &'static str,
}

/// `Wed 9 Dec`: the date at `utc_offset_secs` from UTC, in English whatever
/// the locale, so the device never needs glyphs it doesn't have.
pub fn date_text(now: DateTime<Utc>, utc_offset_secs: i64) -> String {
    let local = DateTime::from_timestamp(now.timestamp() + utc_offset_secs, 0).unwrap_or(now);
    local.format("%a %-d %b").to_string()
}

/// `s` as the device's ASCII font draws it: accents dropped, `đ` read as `d`,
/// anything else outside ASCII removed, cut to [`PLACE_MAX`].
pub fn ascii_name(s: &str) -> String {
    let folded: String = s
        .chars()
        .flat_map(|c| match c {
            'đ' => "d".chars().collect::<Vec<_>>(),
            'Đ' => "D".chars().collect(),
            c => c.to_string().nfd().collect(),
        })
        .filter(|c| c.is_ascii() && !c.is_ascii_control())
        .collect();
    folded.trim().chars().take(PLACE_MAX).collect::<String>().trim_end().to_owned()
}

/// A WMO weather code as one word of at most 11 letters.
pub fn condition(code: i64) -> &'static str {
    match code {
        0 => "Clear",
        1 => "Fair",
        2 => "Partly",
        3 => "Cloudy",
        45 | 48 => "Fog",
        51..=57 => "Drizzle",
        61..=65 => "Rain",
        66 | 67 => "Sleet",
        71..=77 | 85 | 86 => "Snow",
        80..=82 => "Showers",
        95..=99 => "Storm",
        _ => "",
    }
}

fn agent() -> ureq::Agent {
    ureq::Agent::config_builder().http_status_as_error(false).timeout_global(Some(HTTP_TIMEOUT)).build().into()
}

fn get_json(url: &str, query: &[(&str, String)]) -> Result<Value, String> {
    let mut req = agent().get(url).header("User-Agent", &user_agent()).header("Accept", "application/json");
    for (k, v) in query {
        req = req.query(k, v);
    }
    let mut resp = req.call().map_err(|e| e.to_string())?;
    let status = resp.status().as_u16();
    if !(200..300).contains(&status) {
        return Err(format!("{url} answered HTTP {status}"));
    }
    let body = resp.body_mut().read_to_string().map_err(|e| e.to_string())?;
    serde_json::from_str(&body).map_err(|e| e.to_string())
}

fn parse_ip_geo(v: &Value) -> Option<Geo> {
    if v["success"].as_bool() != Some(true) {
        return None;
    }
    Some(Geo {
        name: ascii_name(v["city"].as_str().unwrap_or("")),
        lat: v["latitude"].as_f64()?,
        lon: v["longitude"].as_f64()?,
    })
}

/// `"Springfield, Missouri, United States"` as the name searched for and the
/// regions it must be in.
fn split_city(s: &str) -> (&str, Vec<String>) {
    let mut parts = s.split(',').map(str::trim);
    let name = parts.next().unwrap_or("");
    (name, parts.filter(|p| !p.is_empty()).map(str::to_lowercase).collect())
}

/// The result in each of `regions` (its state or its country), else the first.
fn pick_result<'a>(v: &'a Value, regions: &[String]) -> Option<&'a Value> {
    let all = v["results"].as_array()?;
    let within = |r: &Value| {
        regions.iter().all(|want| {
            ["admin1", "country"]
                .iter()
                .any(|k| r[k].as_str().is_some_and(|s| s.to_lowercase().contains(want.as_str())))
        })
    };
    all.iter().find(|r| within(r)).or_else(|| all.first())
}

/// `"Name, State, Country"` for a geocoding result: what [`suggest`] offers
/// and [`locate`] reads back.
fn result_label(r: &Value) -> String {
    let mut out = String::new();
    for part in [r["name"].as_str(), r["admin1"].as_str(), r["country"].as_str()].into_iter().flatten() {
        if !part.is_empty() && !out.split(", ").any(|p| p == part) {
            if !out.is_empty() {
                out.push_str(", ");
            }
            out.push_str(part);
        }
    }
    out
}

fn parse_city_geo(v: &Value, regions: &[String]) -> Option<Geo> {
    let r = pick_result(v, regions)?;
    Some(Geo {
        name: ascii_name(r["name"].as_str().unwrap_or("")),
        lat: r["latitude"].as_f64()?,
        lon: r["longitude"].as_f64()?,
    })
}

fn parse_forecast(v: &Value, geo: &Geo) -> Option<Weather> {
    let cur = &v["current"];
    Some(Weather {
        place: geo.name.clone(),
        temp_c: cur["temperature_2m"].as_f64()?.round() as i32,
        cond: condition(cur["weather_code"].as_i64().unwrap_or(-1)),
    })
}

/// Where `place` is. `None` for [`Place::Off`].
pub fn locate(place: &Place) -> Result<Option<Geo>, String> {
    match place {
        Place::Off => Ok(None),
        Place::Auto => {
            let v = get_json(GEO_IP_URL, &[("fields", "success,city,latitude,longitude".into())])?;
            parse_ip_geo(&v).map(Some).ok_or_else(|| "the IP lookup found no location".to_owned())
        }
        Place::City(name) => {
            let (city, regions) = split_city(name);
            let v = search(city, if regions.is_empty() { 1 } else { 10 })?;
            parse_city_geo(&v, &regions).map(Some).ok_or_else(|| format!("no place called {name:?}"))
        }
    }
}

fn search(name: &str, count: u32) -> Result<Value, String> {
    get_json(
        GEOCODE_URL,
        &[
            ("name", name.to_owned()),
            ("count", count.to_string()),
            ("language", "en".into()),
            ("format", "json".into()),
        ],
    )
}

/// Up to six places whose name starts like `query` (the part before a
/// comma), as `"Name, State, Country"` labels that [`Place::City`] takes.
pub fn suggest(query: &str) -> Result<Vec<String>, String> {
    let (name, _) = split_city(query);
    if name.chars().count() < 2 {
        return Ok(Vec::new());
    }
    let v = search(name, 6)?;
    let mut labels: Vec<String> = v["results"].as_array().into_iter().flatten().map(result_label).collect();
    labels.dedup();
    Ok(labels)
}

/// Current conditions at `geo`.
pub fn fetch(geo: &Geo) -> Result<Weather, String> {
    let v = get_json(
        FORECAST_URL,
        &[
            ("latitude", geo.lat.to_string()),
            ("longitude", geo.lon.to_string()),
            ("current", "temperature_2m,weather_code".into()),
        ],
    )?;
    parse_forecast(&v, geo).ok_or_else(|| "the forecast had no current temperature".to_owned())
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn setting_spellings() {
        assert_eq!(Place::parse(""), Place::Auto);
        assert_eq!(Place::parse(" Auto "), Place::Auto);
        assert_eq!(Place::parse("OFF"), Place::Off);
        assert_eq!(Place::parse("Da Nang"), Place::City("Da Nang".into()));
        for p in [Place::Auto, Place::Off, Place::City("Da Nang".into())] {
            assert_eq!(Place::parse(p.as_config()), p);
        }
    }

    #[test]
    fn date_follows_the_offset() {
        let now = DateTime::parse_from_rfc3339("2026-12-09T20:00:00Z").unwrap().with_timezone(&Utc);
        assert_eq!(date_text(now, 0), "Wed 9 Dec");
        assert_eq!(date_text(now, 7 * 3600), "Thu 10 Dec", "past midnight there");
    }

    #[test]
    fn names_become_ascii() {
        assert_eq!(ascii_name("Đà Nẵng"), "Da Nang");
        assert_eq!(ascii_name("Zürich"), "Zurich");
        assert_eq!(ascii_name("東京"), "");
        assert_eq!(ascii_name("Llanfairpwllgwyngyllgogerychwyrndrobwllllantysiliogogogoch"), "Llanfairpwllgwyngyllgog");
    }

    #[test]
    fn suggestions_name_their_region_and_pick_it_back() {
        let v = json!({"results": [
            {"name": "Springfield", "admin1": "Illinois", "country": "United States", "latitude": 39.8, "longitude": -89.6},
            {"name": "Springfield", "admin1": "Missouri", "country": "United States", "latitude": 37.2, "longitude": -93.3},
            {"name": "Singapore", "admin1": "Singapore", "country": "Singapore", "latitude": 1.3, "longitude": 103.8},
        ]});
        let labels: Vec<_> = v["results"].as_array().unwrap().iter().map(result_label).collect();
        assert_eq!(labels[1], "Springfield, Missouri, United States");
        assert_eq!(labels[2], "Singapore", "a repeated part is said once");

        let (name, regions) = split_city(&labels[1]);
        assert_eq!(name, "Springfield");
        assert_eq!(parse_city_geo(&v, &regions).unwrap().lat, 37.2);
        assert_eq!(parse_city_geo(&v, &[]).unwrap().lat, 39.8, "no region: the first");
        assert_eq!(parse_city_geo(&v, &["texas".to_owned()]).unwrap().lat, 39.8, "unknown region: the first");
        assert_eq!(suggest("a").unwrap(), Vec::<String>::new(), "one letter asks nothing");
    }

    #[test]
    fn words_fit_the_device() {
        for code in 0..=99 {
            assert!(condition(code).len() <= 11);
        }
        assert_eq!(condition(3), "Cloudy");
        assert_eq!(condition(63), "Rain");
        assert_eq!(condition(1234), "");
    }

    #[test]
    fn parses_the_three_answers() {
        let ip = json!({"success": true, "city": "Hà Nội", "latitude": 21.03, "longitude": 105.85});
        let geo = parse_ip_geo(&ip).unwrap();
        assert_eq!((geo.name.as_str(), geo.lat), ("Ha Noi", 21.03));
        assert_eq!(parse_ip_geo(&json!({"success": false, "message": "limit"})), None);

        let city = json!({"results": [{"name": "Đà Nẵng", "latitude": 16.07, "longitude": 108.22}]});
        assert_eq!(parse_city_geo(&city, &[]).unwrap().name, "Da Nang");
        assert_eq!(parse_city_geo(&json!({"generationtime_ms": 0.4}), &[]), None);

        let wx = json!({"current": {"temperature_2m": 24.6, "weather_code": 3}});
        let w = parse_forecast(&wx, &geo).unwrap();
        assert_eq!((w.place.as_str(), w.temp_c, w.cond), ("Ha Noi", 25, "Cloudy"));
        assert_eq!(parse_forecast(&json!({"current": {}}), &geo), None);
        let cold = json!({"current": {"temperature_2m": -3.4, "weather_code": 71}});
        assert_eq!(parse_forecast(&cold, &geo).unwrap().temp_c, -3);
    }
}
