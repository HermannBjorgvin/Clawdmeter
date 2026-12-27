//! The town of Voxel World: how far Clawd's home has grown with the work done
//! with Claude, and how much it has crumbled since. The device only draws it
//! (`tn` and `wn`, `firmware/src/voxel/world_town.h`); all the counting is
//! here, by the numbers of [`PACE`].
//!
//! Pure but for [`load`] and [`save`]. What counts, and what doesn't:
//!
//! * A day is a day of this computer's local time. It is worth 0 to 1
//!   ([`Pace::day`]) and never more than 1, whoever and however many worked.
//! * There is one town for the computer, not one for each account: every
//!   Claude account's use counts, whichever the device shows. Codex accounts
//!   don't count, neither as work nor against it: their numbers never reach
//!   Clawd, and the device leaves his world for them.
//! * A day was used when Claude Code was prompted (hooks, or its history for
//!   the days the app was off), when a 5-hour window began on it (the app
//!   itself never starts one), or when a meter rose by more than the app's own
//!   probes explain.
//! * How much is how far each account's weekly % rose, against its own last
//!   reading ([`Mark`]). A spend-capped account's counts by the length of its
//!   period.
//! * A day is quiet once it is over and nothing was done on it. Today's own
//!   hours never count against it.
//! * Time passes only with an answer from Claude: while no poll gets through
//!   nothing grows and nothing crumbles, and the days are settled by the next
//!   one that does. So a failed poll or a computer that was off is never a
//!   quiet day by itself.
//! * And it passes only while the server's clock agrees with this computer's
//!   ([`UsageReading::clock_right`]): the engine sees to that.

use std::collections::{BTreeMap, BTreeSet};
use std::io::Write as _;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::probe::WINDOW_SECS;
use crate::usage::{SpendPeriod, UsageReading, Window};

/// Every number of the pace.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Pace {
    /// What a day is worth on which Claude was used at all.
    pub used: f64,
    /// The points of a weekly limit that make it a full day (1).
    pub full_points: f64,
    /// Prompts that stand for as many points, on days nobody read a meter
    /// (from Claude Code's history).
    pub full_prompts: f64,
    /// Full days from each century to the next, from the 17th on.
    pub centuries: [f64; 5],
    /// Quiet days that do nothing.
    pub rest: i64,
    /// Quiet days after those in which it goes from good order to ruins.
    pub decay: i64,
    /// So many more, and a century is lost, and so on.
    pub fall: i64,
    /// Full days that put ruins in good order again.
    pub repair: f64,
    /// How much faster than the first time a century comes back.
    pub again: f64,
}

/// The pace: a new century within the first days, so that somebody new sees the
/// town grow, and each later one takes longer, so that it lasts for months.
pub const PACE: Pace = Pace {
    used: 0.35,
    full_points: 10.0,
    full_prompts: 25.0,
    centuries: [3.0, 7.0, 14.0, 21.0, 30.0],
    rest: 3,
    decay: 4,
    fall: 4,
    repair: 1.0,
    again: 2.0,
};

/// So much from one century to the next (`TOWN_AGE` in the firmware).
const CENTURY: f64 = 1000.0;
/// The 22nd century has come: there it stays. The rest of the device's range
/// (up to 5999) is for what may once come after it.
const TOP: f64 = CENTURY * PACE.centuries.len() as f64;
/// Ruins.
const WORN: f64 = 100.0;
/// Two resets this close are the same one, told by two sources (s).
const RESET_SLACK: i64 = 2 * 3600;
/// A drop by more than this in a running window is Anthropic starting it
/// over, a smaller one two sources that round differently.
const SAME_WINDOW_DROP: u32 = 5;
/// Days worked through one by one; whatever stood before these is gone.
const LONGEST: i64 = 400;
/// The state file's version.
const VERSION: u32 = 1;

impl Pace {
    /// What a day is worth, 0 to 1.
    fn day(&self, d: &Day) -> f64 {
        if !d.used {
            return 0.0;
        }
        exact(self.used + (1.0 - self.used) * (d.points / self.full_points).clamp(0.0, 1.0))
    }
}

/// Four decimals, so what is kept in the file is what was counted with.
fn exact(v: f64) -> f64 {
    (v * 1e4).round() / 1e4
}

/// Now, and the clock on the wall.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct LocalTime {
    /// Unix seconds.
    pub now: i64,
    /// Seconds east of UTC.
    pub utc_offset_secs: i64,
}

impl LocalTime {
    /// The local day `ts` falls on, in days since 1970.
    pub fn day_of(&self, ts: i64) -> i64 {
        ts.saturating_add(self.utc_offset_secs).div_euclid(86_400)
    }

    fn today(&self) -> i64 {
        self.day_of(self.now)
    }
}

/// What is known of one day that isn't settled yet.
#[derive(Debug, Clone, Copy, Default, PartialEq, Serialize, Deserialize)]
struct Day {
    /// Claude was used on it.
    used: bool,
    /// Points of a weekly limit that went on it.
    points: f64,
}

/// What an account's percentage is a percentage of.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
enum Limit {
    /// The weekly limit, with a 5-hour one or alone.
    Week,
    /// A spend cap.
    Spend,
}

/// Where an account's meter stood when it was last read.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
struct Mark {
    limit: Limit,
    pct: u32,
    resets_at: Option<i64>,
    /// The local day of that reading.
    day: i64,
}

/// The town, and all it takes to go on counting after a restart.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Town {
    v: u32,
    /// 0 to [`TOP`].
    built: f64,
    /// 0 to [`WORN`].
    wear: f64,
    /// The furthest it has ever been.
    best: f64,
    /// The day being counted. Everything before it is settled.
    day: i64,
    /// What of that day has gone into the town already.
    done: f64,
    /// Quiet days up to it.
    quiet: i64,
    /// That day, and those since, as far as something is known of them.
    days: BTreeMap<i64, Day>,
    /// By config dir.
    marks: BTreeMap<String, Mark>,
    /// The config dirs whose history has been counted.
    #[serde(default)]
    counted: BTreeSet<String>,
}

/// The limit whose points count, in points of a weekly one: the week, else
/// the spend cap. `None`: this answer has neither.
fn limit_of(r: &UsageReading) -> Option<(Limit, Window, f64)> {
    if let Some(w) = &r.week {
        return Some((Limit::Week, w.clone(), 1.0));
    }
    let s = r.spend.as_ref().filter(|_| r.is_spend_only())?;
    Some((Limit::Spend, Window { pct: s.pct, resets_at: s.resets_at }, period_days(s.period) / 7.0))
}

fn period_days(p: Option<SpendPeriod>) -> f64 {
    match p {
        Some(SpendPeriod::Daily) => 1.0,
        Some(SpendPeriod::Weekly) => 7.0,
        Some(SpendPeriod::Monthly) | None => 30.0,
    }
}

impl Town {
    /// The first time: as if somebody had counted all along. `prompts` is how
    /// many Claude Code got on each local day ([`crate::history`]); without
    /// any it is the beginning of the 17th century.
    pub fn begin(prompts: &BTreeMap<i64, u32>, at: LocalTime) -> Self {
        let today = at.today();
        let mut town = Town::new(today);
        for (d, n) in prompts.range(..=today) {
            // As it stood when that day began. Of one that has gone back to
            // the start nothing is kept: there never was one, so there are no
            // ruins of it either.
            town.settle(LocalTime { now: d * 86_400, utc_offset_secs: 0 });
            if town.built == 0.0 {
                town = Town::new(*d);
            }
            town.days.insert(*d, prompted(*n));
        }
        town.settle(at);
        if town.built == 0.0 && town.done == 0.0 {
            town = Town::new(today);
        }
        town
    }

    fn new(day: i64) -> Self {
        Town {
            v: VERSION,
            built: 0.0,
            wear: 0.0,
            best: 0.0,
            day,
            done: 0.0,
            quiet: 0,
            days: BTreeMap::new(),
            marks: BTreeMap::new(),
            counted: BTreeSet::new(),
        }
    }

    /// Whether the history of this config dir is in it ([`Town::counts`]).
    pub fn has_counted(&self, folder: &Path) -> bool {
        self.counted.contains(&*folder.to_string_lossy())
    }

    /// The history of these is in it from now on, and never counts again.
    pub fn counts(&mut self, folders: &[PathBuf]) {
        self.counted.extend(folders.iter().map(|f| f.to_string_lossy().into_owned()));
    }

    /// An account was added: the days before today count by as much as they
    /// would have made of a town with it from the start. Both are prompts of
    /// each local day, `with` that account and `without` it.
    pub fn add_history(&mut self, with: &BTreeMap<i64, u32>, without: &BTreeMap<i64, u32>, at: LocalTime) {
        let earlier = |p: &BTreeMap<i64, u32>| p.range(..at.today()).map(|(d, n)| (*d, *n)).collect::<BTreeMap<_, _>>();
        let (with, without) = (earlier(with), earlier(without));
        if with == without {
            return;
        }
        let (with, without) = (Town::begin(&with, at), Town::begin(&without, at));
        self.wear = self.wear.min(with.wear);
        self.quiet = self.quiet.min(with.quiet);
        self.work((with.full_days() - without.full_days()).max(0.0));
    }

    /// How many full days of work it takes to get this far.
    fn full_days(&self) -> f64 {
        let part = |i| (self.built / CENTURY - i as f64).clamp(0.0, 1.0);
        PACE.centuries.iter().enumerate().map(|(i, days)| part(i) * days).sum()
    }

    /// After a restart, or switched on again: Claude Code's prompts, for the
    /// days nobody counted. They stand in for the meters on days that began and
    /// ended uncounted; what the first and the last of them were worth the
    /// meters say.
    pub fn remember(&mut self, prompts: &BTreeMap<i64, u32>, at: LocalTime) {
        let today = at.today();
        for (d, n) in prompts.range(self.day..).take_while(|(d, _)| **d <= today) {
            let day = self.days.entry(*d).or_default();
            day.used = true;
            if *d > self.day && *d < today {
                day.points = day.points.max(prompted(*n).points);
            }
        }
    }

    /// A meter rose since the last answer. If a day since then is known to
    /// have been used, the work was done there; a prompt just before midnight
    /// makes no work of the day after it.
    pub fn rose(&mut self, at: LocalTime) {
        if !self.days.range(self.day..).any(|(_, d)| d.used) {
            self.used(at.now, at);
        }
    }

    /// Claude was used at `ts`.
    pub fn used(&mut self, ts: i64, at: LocalTime) {
        if ts > at.now + 60 {
            return;
        }
        // Flying west the date goes back: what happens now is never too late.
        // Past midnight it hasn't: an hour ago was the day before.
        let day = if at.today() < self.day && at.now - ts < 3600 { self.day } else { at.day_of(ts) };
        if day >= self.day {
            self.days.entry(day).or_default().used = true;
        }
        while self.days.len() > LONGEST as usize {
            self.days.pop_first();
        }
    }

    /// What one poll brought back, of every Claude account that answered:
    /// real answers only, never a reading kept or made up. Then the town is
    /// worked out up to now.
    pub fn readings<'a>(&mut self, answers: impl IntoIterator<Item = (&'a Path, &'a UsageReading)>, at: LocalTime) {
        let mut any = false;
        for (account, r) in answers {
            any = true;
            if let Some(reset) = r.session.as_ref().and_then(|w| w.resets_at) {
                self.used((reset.timestamp() - WINDOW_SECS).min(at.now), at);
            }
            if let Some((limit, w, weight)) = limit_of(r) {
                self.meter(&account.to_string_lossy(), limit, &w, weight, at);
            }
        }
        if any {
            self.settle(at);
        }
    }

    /// One account's percentage: how far it rose, and on which days.
    fn meter(&mut self, account: &str, limit: Limit, w: &Window, weight: f64, at: LocalTime) {
        let resets_at = w.resets_at.map(|t| t.timestamp());
        let today = at.today().max(self.day);
        let fresh = Mark { limit, pct: w.pct, resets_at, day: today };
        let Some(mark) = self.marks.get_mut(account).filter(|m| m.limit == limit) else {
            // A first reading, or a limit of another kind: nothing to compare.
            self.marks.insert(account.to_owned(), fresh);
            return;
        };
        let over = mark.resets_at.is_some_and(|t| t <= at.now + RESET_SLACK);
        let same = match (mark.resets_at, resets_at) {
            (Some(a), Some(b)) => (a - b).abs() <= RESET_SLACK,
            (Some(_), None) => !over,
            (None, _) => true,
        };
        let mut from = mark.day;
        let rose = if same {
            if w.pct + SAME_WINDOW_DROP < mark.pct {
                *mark = fresh;
                return;
            }
            let rose = w.pct.saturating_sub(mark.pct);
            // The reset as it was first told: it may differ by seconds each time.
            *mark = Mark { pct: w.pct.max(mark.pct), resets_at: mark.resets_at.or(resets_at), ..fresh };
            rose
        } else {
            let reset = mark.resets_at.map_or(from, |t| at.day_of(t));
            *mark = fresh;
            // The next window, all of it since that reset. Or, while the last one still
            // runs, somebody else's: signed in to another account.
            if over {
                from = from.max(reset);
                w.pct
            } else {
                0
            }
        };
        if rose == 0 {
            return;
        }
        let points = f64::from(rose) * weight;
        let from = from.max(self.day);
        if from >= today {
            self.days.entry(today).or_default().points += points;
            return;
        }
        // It went on the days since that are known to have been used. If none
        // is, on the day of the last reading, after that; and if that wasn't
        // used either nobody can tell: on the latest, at least a point on each.
        let used = |d: &i64| self.days.get(d).is_some_and(|d| d.used);
        let mut on: Vec<i64> = (from + 1..=today).filter(used).collect();
        if on.is_empty() && used(&from) {
            on.push(from);
        } else if on.is_empty() {
            on.extend(today - (today - from).min(i64::from(rose)) + 1..=today);
        }
        for d in &on {
            let day = self.days.entry(*d).or_default();
            day.used = true;
            day.points += points / on.len() as f64;
        }
    }

    /// Work every day up to today into the town.
    fn settle(&mut self, at: LocalTime) {
        // A day less is a journey west: that day just goes on.
        let today = at.today().max(self.day);
        self.day = self.day.max(today - LONGEST);
        loop {
            let work = self.days.get(&self.day).map_or(0.0, |d| PACE.day(d));
            if work > self.done {
                self.quiet = 0;
                self.work(work - self.done);
                self.done = work;
            }
            if self.day == today {
                break;
            }
            if self.done == 0.0 {
                self.quiet_day();
            }
            self.day += 1;
            self.done = 0.0;
        }
        let day = self.day;
        self.days.retain(|d, _| *d >= day);
        for v in [&mut self.built, &mut self.wear, &mut self.best] {
            *v = exact(*v);
        }
    }

    /// So much of a full day's work: it repairs first, and builds after that.
    fn work(&mut self, mut days: f64) {
        let repair = (self.wear / WORN * PACE.repair).min(days);
        self.wear = (self.wear - repair / PACE.repair * WORN).max(0.0);
        days -= repair;
        while days > 0.0 && self.built < TOP {
            let century = ((self.built / CENTURY) as usize).min(PACE.centuries.len() - 1);
            let next = (century + 1) as f64 * CENTURY;
            let again = self.built < self.best;
            let to = if again { next.min(self.best) } else { next };
            let speed = CENTURY / PACE.centuries[century] * if again { PACE.again } else { 1.0 };
            let needs = (to - self.built) / speed;
            if needs <= days {
                self.built = to;
                days -= needs;
            } else {
                self.built += speed * days;
                days = 0.0;
            }
        }
        self.best = self.best.max(self.built);
    }

    /// Another quiet day is over. Each century stands in ruins for as long,
    /// the last one too, before it is gone.
    fn quiet_day(&mut self) {
        self.quiet += 1;
        let ruins = self.quiet - PACE.rest - PACE.decay;
        if ruins > 0 && ruins % PACE.fall == 0 {
            self.built = (self.built - CENTURY).max(0.0);
        } else if self.quiet > PACE.rest {
            self.wear = (self.wear + WORN / PACE.decay as f64).min(WORN);
        }
    }

    /// What the device is told: `tn`, 0 to 5999 (century * 1000 + how far it
    /// is built towards the next), and `wn`, 0 to 100.
    pub fn shown(&self) -> (u16, u8) {
        // A third of a century three times over is a century.
        ((self.built + 0.01).clamp(0.0, TOP) as u16, self.wear.round().clamp(0.0, WORN) as u8)
    }

    /// As it is written to its file.
    pub fn to_json(&self) -> String {
        serde_json::to_string(self).expect("the town serializes")
    }

    fn from_json(text: &str) -> Result<Self, LoadError> {
        let v: serde_json::Value = serde_json::from_str(text).map_err(|_| LoadError::Damaged)?;
        if v.get("v").and_then(serde_json::Value::as_u64).is_some_and(|v| v > u64::from(VERSION)) {
            return Err(LoadError::Newer);
        }
        let mut t: Town = serde_json::from_value(v).map_err(|_| LoadError::Damaged)?;
        t.best = t.best.clamp(0.0, TOP);
        t.built = t.built.clamp(0.0, t.best);
        t.wear = t.wear.clamp(0.0, WORN);
        t.done = t.done.clamp(0.0, 1.0);
        t.quiet = t.quiet.max(0);
        if t.counted.is_empty() {
            // From before it was noted.
            t.counted = t.marks.keys().cloned().collect();
        }
        Ok(t)
    }
}

/// A day known only by its prompts.
fn prompted(n: u32) -> Day {
    Day { used: n > 0, points: exact(f64::from(n) / PACE.full_prompts * PACE.full_points).min(PACE.full_points) }
}

/// Why there is no town in its file.
#[derive(Debug)]
pub enum LoadError {
    /// It isn't one: cut off, or edited.
    Damaged,
    /// A later version of the app wrote it. Not ours to overwrite.
    Newer,
    /// It is there and can't be read.
    Io(std::io::Error),
}

impl std::fmt::Display for LoadError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            LoadError::Damaged => write!(f, "damaged"),
            LoadError::Newer => write!(f, "written by a later version"),
            LoadError::Io(e) => write!(f, "{e}"),
        }
    }
}

/// Read the town. `None`: there is no file, so nobody has counted yet.
pub fn load(path: &Path) -> Result<Option<Town>, LoadError> {
    match std::fs::read(path) {
        Ok(bytes) => Town::from_json(&String::from_utf8_lossy(&bytes)).map(Some),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(None),
        Err(e) => Err(LoadError::Io(e)),
    }
}

/// Write [`Town::to_json`], all of it or nothing: it takes months to grow.
pub fn save(path: &Path, json: &str) -> std::io::Result<()> {
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir)?;
    }
    let tmp = path.with_extension("json.tmp");
    let mut f = std::fs::File::create(&tmp)?;
    f.write_all(json.as_bytes())?;
    f.sync_all()?;
    drop(f);
    std::fs::rename(tmp, path)
}

#[cfg(test)]
mod tests {
    use super::*;
    use chrono::{TimeZone, Utc};

    /// A Monday, 00:00 UTC.
    const MONDAY: i64 = 1_760_313_600;
    const DAY: i64 = 86_400;
    const HOUR: i64 = 3600;

    fn at(now: i64) -> LocalTime {
        LocalTime { now, utc_offset_secs: 0 }
    }

    fn week(pct: u32, resets_at: i64) -> UsageReading {
        UsageReading {
            week: Some(Window { pct, resets_at: Utc.timestamp_opt(resets_at, 0).single() }),
            ..Default::default()
        }
    }

    /// Somebody at a computer, one account, polled every hour of the day.
    struct Someone {
        town: Town,
        now: i64,
        pct: u32,
        resets_at: i64,
    }

    impl Someone {
        fn new() -> Self {
            Someone {
                town: {
                    let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
                    town.counts(&["/h/.claude".into()]);
                    town
                },
                now: MONDAY,
                pct: 0,
                resets_at: MONDAY + 3 * DAY,
            }
        }

        fn poll(&mut self) {
            while self.now >= self.resets_at {
                self.resets_at += 7 * DAY;
                self.pct = 0;
            }
            let r = week(self.pct, self.resets_at);
            self.town.readings([(Path::new("/h/.claude"), &r)], at(self.now));
        }

        /// A day from midnight to midnight: so many points, a few an hour from 9 on.
        fn day(&mut self, points: u32) {
            self.poll();
            for hour in 0..24 {
                self.now += HOUR;
                let to_do = (points * (hour + 1).clamp(9, 18) - points * 9) / 9;
                let had = (points * hour.clamp(9, 18) - points * 9) / 9;
                self.pct += to_do - had;
                if to_do > had {
                    self.town.used(self.now - 60, at(self.now));
                }
                if hour < 23 {
                    self.poll();
                }
            }
        }

        fn days(&mut self, n: usize, points: u32) -> (u16, u8) {
            (0..n).for_each(|_| self.day(points));
            self.town.shown()
        }
    }

    #[test]
    fn full_days_come_through_the_centuries() {
        let mut s = Someone::new();
        assert_eq!(s.town.shown(), (0, 0));
        assert_eq!(s.days(3, 10), (1000, 0), "the 18th century in the first week");
        assert_eq!(s.days(7, 10), (2000, 0));
        assert_eq!(s.days(14, 14), (3000, 0), "a day is never more than one");
        assert_eq!(s.days(21, 10), (4000, 0));
        assert_eq!(s.days(29, 10).0 / 1000, 4);
        assert_eq!(s.days(1, 10), (5000, 0), "the 22nd after 75 of them");
        assert_eq!(s.days(5, 10), (5000, 0), "and there it stays");
    }

    #[test]
    fn a_small_job_every_day_gets_on_as_well() {
        let mut s = Someone::new();
        s.days(1, 1);
        // .35 for the day and a tenth of the rest, of three days.
        assert_eq!(s.town.shown(), (138, 0));
        assert_eq!(s.days(6, 1).0 / 1000, 0);
        assert_eq!(s.days(1, 1).0 / 1000, 1);
        assert_eq!(s.days(170, 1).0 / 1000, 4);
        assert_eq!(s.days(5, 1), (5000, 0), "after half a year");
    }

    #[test]
    fn using_it_without_a_point_to_show_for_it_counts() {
        let mut s = Someone::new();
        s.poll();
        s.now += 10 * HOUR;
        s.town.used(s.now, at(s.now));
        assert_eq!(s.town.shown(), (0, 0), "not before Claude has answered");
        s.poll();
        assert_eq!(s.town.shown(), (116, 0));
        // The first of the points takes it on from there.
        s.pct = 5;
        s.poll();
        assert_eq!(s.town.shown(), (225, 0));
        s.poll();
        assert_eq!(s.town.shown(), (225, 0));
    }

    #[test]
    fn a_window_that_began_today_is_a_day_used() {
        let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
        let mut r = week(20, MONDAY + 3 * DAY);
        town.readings([(Path::new("/a"), &r)], at(MONDAY + HOUR));
        assert_eq!(town.shown().0, 0, "a first reading is no work");
        // Began at 20:00, seen at 22:00. After midnight it is still that one.
        r.session = Some(Window { pct: 3, resets_at: Utc.timestamp_opt(MONDAY + 25 * HOUR, 0).single() });
        town.readings([(Path::new("/a"), &r)], at(MONDAY + 22 * HOUR));
        assert_eq!(town.shown().0, 116);
        town.readings([(Path::new("/a"), &r)], at(MONDAY + 24 * HOUR + 600));
        assert_eq!(town.shown().0, 116);
    }

    /// Ten full days up to a Friday: it is over, just now.
    fn friday() -> Someone {
        let mut s = Someone::new();
        s.now = MONDAY - 5 * DAY;
        s.resets_at = MONDAY + DAY;
        s.town = Town::begin(&BTreeMap::new(), at(s.now));
        assert_eq!(s.days(10, 10), (2000, 0));
        s
    }

    #[test]
    fn a_quiet_day_counts_when_it_is_over() {
        let mut s = friday();
        let mut hours = |n: i64| {
            let mut seen = Vec::new();
            for _ in 0..n {
                s.poll();
                seen.push(s.town.shown());
                s.now += HOUR;
            }
            seen
        };
        // Saturday to Monday, and all of Tuesday from midnight to midnight.
        assert_eq!(hours(4 * 24), vec![(2000, 0); 96], "a long weekend shows nothing the morning after");
        // Nobody came: Wednesday, all day.
        assert_eq!(hours(24), vec![(2000, 25); 24]);
        assert_eq!(hours(1), [(2000, 50)]);
    }

    #[test]
    fn each_century_stands_in_ruins_for_four_days() {
        let mut s = Someone::new();
        s.days(75, 10);
        let mut lost = Vec::new();
        for day in 1..=40 {
            let before = s.town.shown();
            s.day(0);
            s.poll();
            let now = s.town.shown();
            assert_eq!(now.1, [0, 0, 0, 25, 50, 75][..].get(day - 1).copied().unwrap_or(100));
            if now.0 != before.0 {
                lost.push((day, now.0));
            }
        }
        assert_eq!(lost, [(11, 4000), (15, 3000), (19, 2000), (23, 1000), (27, 0)]);
    }

    #[test]
    fn work_repairs_first_and_what_was_there_comes_back_twice_as_fast() {
        let mut s = Someone::new();
        s.days(10, 10);
        assert_eq!(s.town.shown(), (2000, 0));
        s.days(11, 0);
        s.poll();
        assert_eq!(s.town.shown(), (1000, 100));
        assert_eq!(s.days(1, 10), (1000, 0), "a full day puts it in order");
        assert_eq!(s.days(1, 10), (1285, 0), "two of seven days in one");
        assert_eq!(s.days(2, 10), (1857, 0));
        // The rest of what was there, and from then on at the usual pace.
        assert_eq!(s.days(1, 10), (2035, 0));
    }

    #[test]
    fn a_weekly_reset_is_neither_work_nor_a_loss() {
        let a = Path::new("/a");
        let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
        let reset = MONDAY + 12 * HOUR;
        town.readings([(a, &week(97, reset))], at(reset - 600));
        town.used(reset - 60, at(reset - 60));
        town.readings([(a, &week(97, reset))], at(reset - 60));
        assert_eq!(town.shown().0, 116);
        town.readings([(a, &week(0, reset + 7 * DAY))], at(reset + 60));
        assert_eq!(town.shown().0, 116);
        town.readings([(a, &week(2, reset + 7 * DAY))], at(reset + 600));
        assert_eq!(town.shown().0, 160, "2 points of the new window");
        // The answer may leave the reset out until the week has begun.
        let mut none = week(0, 0);
        none.week.as_mut().unwrap().resets_at = None;
        town.readings([(a, &none)], at(reset + 700));
        town.readings([(a, &week(2, reset + 7 * DAY))], at(reset + 800));
        assert_eq!(town.shown().0, 160, "not twice");
    }

    #[test]
    fn two_sources_that_round_differently_are_no_work() {
        let a = Path::new("/a");
        let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
        let reset = MONDAY + 4 * DAY;
        town.used(MONDAY, at(MONDAY));
        for i in 0..200 {
            town.readings([(a, &week(20 + (i as u32 & 1), reset - (i & 1) * 50))], at(MONDAY + i * 60));
        }
        assert_eq!(town.shown().0, 138, "the one point there may be");
        // Anthropic starts the week over in the middle: it goes on from there.
        town.readings([(a, &week(0, reset))], at(MONDAY + 4 * HOUR));
        town.readings([(a, &week(3, reset))], at(MONDAY + 5 * HOUR));
        assert_eq!(town.shown().0, 203);
    }

    #[test]
    fn accounts_add_up_whichever_is_shown_and_a_new_login_is_no_work() {
        let (a, b) = (Path::new("/a"), Path::new("/b"));
        let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
        let now = MONDAY + 9 * HOUR;
        town.used(now, at(now));
        town.readings([(a, &week(10, MONDAY + 2 * DAY)), (b, &week(60, MONDAY + 3 * DAY))], at(now));
        town.readings([(a, &week(15, MONDAY + 2 * DAY)), (b, &week(65, MONDAY + 3 * DAY))], at(now + 60));
        assert_eq!(town.shown().0, 333, "5 and 5 are 10");
        // The next day somebody else signs in to the first folder.
        let now = now + DAY;
        town.used(now, at(now));
        town.readings([(a, &week(80, MONDAY + 5 * DAY))], at(now));
        assert_eq!(town.shown().0, 450);
        town.readings([(a, &week(81, MONDAY + 5 * DAY))], at(now + 60));
        assert_eq!(town.shown().0, 471);
    }

    #[test]
    fn a_spend_cap_counts_by_the_length_of_its_period() {
        let spend = |pct, period| UsageReading {
            spend: Some(crate::usage::Spend {
                pct,
                resets_at: Utc.timestamp_opt(MONDAY + DAY, 0).single(),
                period: Some(period),
            }),
            ..Default::default()
        };
        for (period, points, town_after) in
            [(SpendPeriod::Weekly, 5, 225), (SpendPeriod::Monthly, 7, 333), (SpendPeriod::Daily, 35, 225)]
        {
            let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
            town.used(MONDAY, at(MONDAY));
            town.readings([(Path::new("/a"), &spend(20, period))], at(MONDAY));
            town.readings([(Path::new("/a"), &spend(20 + points, period))], at(MONDAY + 60));
            assert_eq!(town.shown().0, town_after, "{period:?}");
            // The same folder on a subscription: another meter.
            town.readings([(Path::new("/a"), &week(90, MONDAY + DAY))], at(MONDAY + 120));
            assert_eq!(town.shown().0, town_after);
        }
    }

    #[test]
    fn polls_that_fail_are_no_quiet_days() {
        let mut s = Someone::new();
        s.days(3, 10);
        // Three weeks in which nothing gets through, and prompts now and then.
        s.now += 21 * DAY;
        assert_eq!(s.town.shown(), (1000, 0));
        s.town.used(s.now, at(s.now));
        assert_eq!(s.town.shown(), (1000, 0));
    }

    #[test]
    fn the_days_the_app_was_off() {
        let start = |s: &mut Someone| {
            s.days(10, 10);
            s.poll();
            // As after a restart.
            s.town = Town::from_json(&s.town.to_json()).unwrap();
            s.now += 5 * DAY + 9 * HOUR;
        };
        // Nobody did anything.
        let mut s = Someone::new();
        start(&mut s);
        s.poll();
        assert_eq!(s.town.shown(), (2000, 50));
        // Claude Code was at work on four of them, says its history.
        let mut s = Someone::new();
        start(&mut s);
        let today = at(s.now).today();
        s.town.remember(&(1..5).map(|i| (today - i, 25)).collect(), at(s.now));
        s.poll();
        assert_eq!(s.town.shown(), (2000 + 4 * 1000 / 14, 0));
        // Or something else was, and only the meter tells: 3 points, so on
        // three days, today and the two before it.
        let mut s = Someone::new();
        start(&mut s);
        s.poll();
        let before = s.town.shown();
        let mut s = Someone::new();
        start(&mut s);
        s.pct += 3;
        s.poll();
        assert!(before.1 > 0 && s.town.shown().1 == 0, "{before:?} {:?}", s.town.shown());
        assert_eq!(s.town.shown().0, 2000 + (3.0 * 0.415 * 1000.0 / 14.0) as u16);
    }

    #[test]
    fn a_weekend_asleep_is_not_worked_through() {
        let mut s = Someone::new();
        s.days(5, 10);
        let friday = s.town.shown().0;
        // Monday at nine, two points and a prompt: Monday's.
        s.now += 2 * DAY + 9 * HOUR;
        s.pct += 2;
        s.town.used(s.now, at(s.now));
        s.poll();
        assert_eq!(s.town.shown(), (1354, 0), "{friday}");
    }

    #[test]
    fn what_was_done_after_the_last_reading_is_yesterdays() {
        let mut s = Someone::new();
        s.now += 20 * HOUR;
        s.poll();
        s.town.used(s.now, at(s.now));
        s.now += 13 * HOUR;
        s.pct += 10;
        s.poll();
        assert_eq!(s.town.shown(), (333, 0));
        assert!(!s.town.days.contains_key(&s.town.day), "nothing yet today");
    }

    #[test]
    fn work_belongs_to_the_day_it_was_done_on() {
        // Saturday's last points are read days later: they are Saturday's,
        // and the days off stay days off.
        for (days_off, shown) in [(2, (2000, 0)), (4, (2000, 25)), (6, (2000, 75))] {
            let mut s = friday();
            // Work until six, and some more after the last reading.
            s.now += 18 * HOUR;
            s.resets_at = s.now + 7 * DAY;
            s.town.used(s.now, at(s.now));
            s.poll();
            s.town = Town::from_json(&s.town.to_json()).unwrap();
            s.pct += 5;
            s.now += DAY - 9 * HOUR + days_off * DAY;
            s.poll();
            let half = (0.675 * 1000.0 / 14.0) as u16;
            assert_eq!(s.town.shown(), (shown.0 + half, shown.1), "{days_off} days off");
        }
        // Of a new week nothing was done before it began: Monday's.
        let mut s = friday();
        s.now += 18 * HOUR;
        s.resets_at = s.now + DAY + HOUR;
        s.town.used(s.now, at(s.now));
        s.poll();
        s.now += DAY + 15 * HOUR;
        s.resets_at += 7 * DAY;
        s.pct = 1;
        s.poll();
        assert!(s.town.days[&s.town.day].used);
        // A prompt before midnight, answered after it.
        let mut s = friday();
        s.now += 23 * HOUR;
        s.poll();
        s.town.used(s.now + 50 * 60, at(s.now + 50 * 60));
        (s.now, s.pct) = (s.now + 65 * 60, s.pct + 1);
        s.town.rose(at(s.now));
        s.poll();
        assert!(!s.town.days.contains_key(&s.town.day), "the day after is still quiet");
        // More after that, and it isn't.
        (s.now, s.pct) = (s.now + 600, s.pct + 1);
        s.town.rose(at(s.now));
        s.poll();
        assert!(s.town.days[&s.town.day].used);
    }

    #[test]
    fn an_account_added_later_brings_its_days() {
        let now = at(MONDAY + 9 * HOUR);
        let today = now.today();
        let days = |r: std::ops::Range<i64>, n: u32| r.map(|i| (today - i, n)).collect::<BTreeMap<_, _>>();
        let first = days(1..2, 30);
        let mut town = Town::begin(&first, now);
        town.counts(&["/a".into()]);
        assert_eq!(town.shown(), (333, 0));
        // One with nothing before today changes nothing.
        let was = town.clone();
        let mut with = first.clone();
        with.insert(today, 40);
        town.add_history(&with, &first, now);
        assert_eq!(town, was);
        // One with a hundred full days, yesterday among them: once.
        town.add_history(&days(1..101, 30), &first, now);
        assert_eq!(town.shown(), (5000, 0));
        // Somebody away from the first, and at work with the second.
        let old = days(10..20, 40);
        let mut town = Town::begin(&old, now);
        assert_eq!(town.shown(), (2000, 100));
        let mut with = old.clone();
        with.extend(days(1..3, 40));
        town.add_history(&with, &old, now);
        assert_eq!((town.shown().1, town.quiet), (0, 0));
        assert!(!town.has_counted(Path::new("/a")) && was.has_counted(Path::new("/a")));
    }

    // A window that began late in the evening is asked about until long after
    // midnight, and makes no work of the next day.
    #[test]
    fn one_evening_is_one_day() {
        let began = MONDAY + 23 * HOUR + 1800;
        let mut town = Town::begin(&BTreeMap::new(), at(began));
        let mut r = week(3, MONDAY + 5 * DAY);
        r.session = Some(Window { pct: 2, resets_at: Utc.timestamp_opt(began + WINDOW_SECS, 0).single() });
        for now in (began..began + WINDOW_SECS).step_by(300) {
            town.readings([(Path::new("/h/.claude"), &r)], at(now));
            assert_eq!(town.shown(), (116, 0), "{} min later", (now - began) / 60);
        }
        r.session = None;
        town.readings([(Path::new("/h/.claude"), &r)], at(MONDAY + 2 * DAY));
        assert_eq!((town.shown(), town.quiet), ((116, 0), 1), "Tuesday was a quiet day");
    }

    #[test]
    fn another_time_zone() {
        let mut s = Someone::new();
        s.days(3, 10);
        s.poll();
        let was = s.town.clone();
        // West: yesterday again. Nothing is lost and nothing counts twice.
        let r = week(s.pct, s.resets_at);
        let west = LocalTime { now: s.now + HOUR, utc_offset_secs: -8 * HOUR };
        s.town.readings([(Path::new("/h/.claude"), &r)], west);
        assert_eq!(s.town.shown(), was.shown());
        s.town.used(west.now, west);
        s.town.readings([(Path::new("/h/.claude"), &r)], west);
        assert_eq!(s.town.shown().0, 1050, "what happens now is never too late");
    }

    #[test]
    fn it_begins_with_what_was_done_before() {
        let now = at(MONDAY + 12 * HOUR);
        let today = now.today();
        let begin = |days: Vec<(i64, u32)>| Town::begin(&days.into_iter().collect(), now).shown();
        assert_eq!(begin(vec![]), (0, 0));
        assert_eq!(begin((0..10).map(|i| (today - i, 40)).collect()), (2000, 0));
        assert_eq!(begin((0..10).map(|i| (today - i, 1)).collect()), (1108, 0), "a prompt a day");
        assert_eq!(
            begin((60..135).map(|i| (today - i, 40)).collect()),
            (0, 0),
            "long ago, so there is nothing to see of it"
        );
        assert_eq!(begin(vec![(today - 5000, 9), (today, 25), (today + 3, 25)]), (333, 0));
        assert_eq!(begin((9..19).map(|i| (today - i, 40)).collect()), (2000, 100), "not that long ago");
        // And goes on: the first reading only says where the meter stands.
        let mut town = Town::begin(&BTreeMap::from([(today, 5)]), now);
        let first = town.shown();
        town.readings([(Path::new("/a"), &week(70, now.now + DAY))], now);
        assert_eq!(town.shown(), first);
    }

    #[test]
    fn its_file() {
        let dir = std::env::temp_dir().join(format!("cm-town-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let path = dir.join("state").join("town.json");
        assert!(matches!(load(&path), Ok(None)));
        let mut s = Someone::new();
        s.days(4, 7);
        s.poll();
        save(&path, &s.town.to_json()).unwrap();
        let mut back = load(&path).unwrap().unwrap();
        assert_eq!(back.to_json(), s.town.to_json());
        assert!(!path.with_extension("json.tmp").exists());
        // The same reading again changes nothing, so there is nothing to
        // write, not even with its reset told a few seconds off.
        let json = s.town.to_json();
        s.resets_at += 9;
        s.poll();
        assert_eq!(s.town.to_json(), json);
        back.readings([(Path::new("/h/.claude"), &week(s.pct, s.resets_at))], at(s.now));
        assert_eq!(back.to_json(), json);

        for bad in ["", "{}", "null", "\u{0}\u{0}", &json[..json.len() - 3], &json.replace("\"day\":", "\"dya\":")] {
            std::fs::write(&path, bad).unwrap();
            assert!(matches!(load(&path), Err(LoadError::Damaged)), "{bad:?}");
        }
        std::fs::write(&path, r#"{"v":2}"#).unwrap();
        assert!(matches!(load(&path), Err(LoadError::Newer)));
        assert!(matches!(load(&dir), Err(LoadError::Io(_))));
        // Numbers out of range are brought back into it.
        let mut wild = s.town.clone();
        (wild.built, wild.best, wild.wear, wild.done) = (1e9, 1e9, -5.0, 7.0);
        std::fs::write(&path, wild.to_json()).unwrap();
        assert_eq!(load(&path).unwrap().unwrap().shown(), (5000, 0));
        let _ = std::fs::remove_dir_all(&dir);
    }

    // Whatever comes, in whatever order: it stays in range, one day is worth
    // no more than one, and a restart changes nothing.
    #[test]
    fn anything_goes() {
        let mut seed = 7u64;
        let mut dice = |n: i64| {
            seed = seed.wrapping_mul(6_364_136_223_846_793_005).wrapping_add(1_442_695_040_888_963_407);
            ((seed >> 33) as i64).rem_euclid(n)
        };
        let mut town = Town::begin(&BTreeMap::new(), at(MONDAY));
        let mut now = MONDAY;
        for step in 0..60_000 {
            now += [60, 600, HOUR, DAY, 9 * DAY, -HOUR, -3 * DAY, 400 * DAY]
                [[0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 4, 5, 6][dice(14) as usize]]
                * i64::from(dice(500) > 0)
                + if dice(5000) == 0 { 400 * DAY } else { 0 };
            let t = LocalTime { now, utc_offset_secs: (dice(27) - 12) * HOUR * i64::from(dice(50) == 0) };
            let before = (town.built, town.day);
            match dice(4) {
                0 => town.used(now - dice(3) * DAY, t),
                1 if dice(3) == 0 => town.rose(t),
                1 => town.remember(&BTreeMap::from([(t.today() - dice(5), dice(99) as u32)]), t),
                _ => {
                    let mut r = week(dice(120) as u32, now + dice(9 * DAY) - DAY);
                    if dice(3) == 0 {
                        r.week.as_mut().unwrap().resets_at = None;
                    }
                    town.readings([(Path::new(["/a", "/b"][dice(2) as usize]), &r)], t);
                }
            }
            let days = (town.day - before.1).max(0) as f64 + 1.0;
            assert!(town.built - before.0 <= days * CENTURY / 3.0 * PACE.again + 1e-3, "step {step}");
            assert!((0.0..=TOP).contains(&town.built) && (0.0..=WORN).contains(&town.wear) && town.built <= town.best);
            assert!(town.days.len() <= LONGEST as usize + 1);
            let back = Town::from_json(&town.to_json()).unwrap();
            assert_eq!(back.shown(), town.shown());
        }
    }
}
