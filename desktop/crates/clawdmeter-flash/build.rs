// Use the same catalog as the firmware. No build-time SDK or C preprocessor required.
use std::{env, fs, path::PathBuf};

fn main() {
    let catalog = "../../../firmware/src/boards/diy_esp32/catalog.def";
    println!("cargo:rerun-if-changed={catalog}");
    let source = fs::read_to_string(catalog).unwrap();
    let mut pins = String::new();
    let mut panels = Vec::new();
    let mut controllers = Vec::new();
    for line in source.lines().map(str::trim) {
        if line.is_empty() || line.starts_with("//") {
            continue;
        }
        let (kind, args) = line.strip_suffix(')').unwrap().split_once('(').unwrap();
        let args: Vec<_> = args.split(',').map(str::trim).collect();
        match (kind, args.as_slice()) {
            ("PINS", [name, rest @ ..]) => {
                pins +=
                    &format!("#[allow(non_upper_case_globals)] const PINS_{name}: &[u8] = &[{}];\n", rest.join(","));
            }
            ("CONTROLLER", [name, env, chip, wiring @ .., _, qspi]) => {
                controllers.push((
                    *name,
                    format!(
                        "ControllerSpec {{ env: {env:?}, chip: {chip:?}, pins: PINS_{name}, defaults: [{}], qspi: {} }}",
                        wiring.join(","),
                        *qspi == "1"
                    ),
                ));
            }
            ("PANEL", [id, name, driver, w, h, bus, round, _, _, _, _, turns]) => {
                assert_eq!(id.parse::<usize>().unwrap(), panels.len(), "panel IDs must be sequential");
                assert!(matches!(*bus, "SPI" | "QSPI"));
                panels.push((
                    *name,
                    format!(
                        "PanelSpec {{ driver: {driver:?}, size: ({w},{h}), qspi: {}, round: {}, turns: {turns} }}",
                        *bus == "QSPI",
                        *round == "1"
                    ),
                ));
            }
            _ => panic!("unexpected catalog entry {line}"),
        }
    }
    let mut code = pins;
    for (name, entries) in [("Controller", controllers), ("Panel", panels)] {
        let variants: Vec<_> = entries.iter().map(|(v, _)| *v).collect();
        let specs: Vec<_> = entries.iter().map(|(_, spec)| spec.as_str()).collect();
        let n = entries.len();
        code += &format!(
            "#[allow(non_camel_case_types, missing_docs)]
             #[derive(Debug, Clone, Copy, PartialEq, Eq)]
             #[repr(u8)]
             pub enum {name} {{ {} }}
             impl {name} {{
                 /// All profiles in catalog order.
                 pub const ALL: [Self; {n}] = [Self::{}];
                 const fn spec(self) -> &'static {name}Spec {{
                     const DATA: [{name}Spec; {n}] = [{}];
                     &DATA[self as usize]
                 }}
             }}\n",
            variants.join(","),
            variants.join(",Self::"),
            specs.join(",")
        );
    }
    fs::write(PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("catalog.rs"), code).unwrap();
}
