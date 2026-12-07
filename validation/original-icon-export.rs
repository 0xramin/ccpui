//! Export the original icon geometry as C tables, used only during port development.
use cpui_icons::{IconName, Shape};
use std::io::{self, Write};

fn main() -> io::Result<()> {
    let mut out = io::BufWriter::new(io::stdout().lock());
    for icon in IconName::ALL {
        writeln!(
            out,
            "ICON\t{}\t{:?}\t{}",
            icon.name(),
            icon.category(),
            icon.keywords().join(" ")
        )?;
        for shape in &icon.shapes() {
            match *shape {
                Shape::Line { from, to } => {
                    writeln!(out, "L\t{}\t{}\t{}\t{}\t0", from.0, from.1, to.0, to.1)?
                }
                Shape::Circle { center, radius } => {
                    writeln!(out, "C\t{}\t{}\t{}\t0\t0", center.0, center.1, radius)?
                }
                Shape::Arc {
                    center,
                    radius,
                    start,
                    end,
                } => writeln!(
                    out,
                    "A\t{}\t{}\t{}\t{}\t{}",
                    center.0,
                    center.1,
                    radius,
                    start.to_radians(),
                    end.to_radians()
                )?,
            }
        }
    }
    out.flush()
}
