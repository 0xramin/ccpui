//! Original-library references for the independent C port. Development tooling only.
use cpui::{App, Context, Date, Easing, Offscreen, Sizing, Style, Theme, Ui};
use cpui_icons::{IconName, Shape};
use cpui_render::{Color, Rect, Renderer, Stroke, Wallpaper, WallpaperFit};
#[path = "../../../crates/cpui-notify/src/toast.rs"]
mod notification_toast;
struct Notification { title: String, body: Option<String>, silent: bool }
fn hex_string(text: &str)->String {if text.is_empty(){return "-".to_owned();}text.as_bytes().iter().map(|b|format!("{b:02x}")).collect::<String>()}
use std::{
    fs::{self, File},
    io::{self, Write},
    path::Path,
};

// Only packs the public Color fields; theme transforms below run in original CPUI.
fn argb(color: Color) -> u32 {
    let c=|v:f32| (v.clamp(0.0,1.0)*255.0+0.5) as u32;
    c(color.a)<<24|c(color.r)<<16|c(color.g)<<8|c(color.b)
}
fn color(argb: u32) -> Color {
    Color::hex(argb & 0x00ff_ffff).alpha((argb >> 24) as f32 / 255.0)
}
fn pixels(path: &Path, renderer: &mut Renderer) -> io::Result<()> {
    let snapshot = renderer.snapshot().ok_or_else(|| io::Error::other("no snapshot"))?;
    let mut out = io::BufWriter::new(File::create(path)?);
    for pixel in &snapshot.pixels {
        out.write_all(&pixel.to_le_bytes())?;
    }
    out.flush()
}
struct LayoutProbe {
    mode: usize,
    rects: Vec<Rect>,
}
impl App for LayoutProbe {
    fn ui(&mut self, ui: &mut Ui<'_>) {
        self.rects.clear();
        match self.mode {
            0 => {
                ui.container(Style::row().w(300).h(100).p(10).gap(8)).children(|ui| {
                    for style in [
                        Style::column().w(40).h(20),
                        Style::column().w(Sizing::Grow(1.0)).h(30),
                        Style::column().w(Sizing::Grow(2.0)).h(40),
                    ] {
                        self.rects
                            .push(ui.container(style).children_with_response(|_| {}).1.rect());
                    }
                });
            }
            1 => {
                ui.container(Style::row().w(200).h(50)).children(|ui| {
                    for style in [
                        Style::column().w(Sizing::Grow(1.0)).max_w(30).h(10),
                        Style::column().w(Sizing::Grow(1.0)).h(10),
                    ] {
                        self.rects
                            .push(ui.container(style).children_with_response(|_| {}).1.rect());
                    }
                });
            }
            _ => {}
        }
    }
}
fn main() -> Result<(), Box<dyn std::error::Error>> {
    let dir = std::env::args().nth(1).ok_or("output directory required")?;
    let dir = Path::new(&dir);
    fs::create_dir_all(dir)?;
    let rows = IconName::ALL.len().div_ceil(20);
    let mut renderer =
        Renderer::offscreen(640.0, (rows * 32) as f32, 1.0, color(0xff10_151e))?.with_threads(1);
    renderer.draw(|p| {
        for (i, icon) in IconName::ALL.iter().enumerate() {
            let x = (i % 20 * 32 + 4) as f32;
            let y = (i / 20 * 32 + 4) as f32;
            let strokes: Vec<_> = icon
                .shapes()
                .iter()
                .map(|shape| match *shape {
                    Shape::Line { from, to } => {
                        Stroke::Line(from.0 + x, from.1 + y, to.0 + x, to.1 + y)
                    }
                    Shape::Circle { center, radius } => {
                        Stroke::Circle(center.0 + x, center.1 + y, radius)
                    }
                    Shape::Arc {
                        center,
                        radius,
                        start,
                        end,
                    } => Stroke::Arc(
                        center.0 + x,
                        center.1 + y,
                        radius,
                        start.to_radians(),
                        end.to_radians(),
                    ),
                })
                .collect();
            p.stroke(&strokes, 2.0, color(0xbfed_f4fa), p.bounds());
        }
    });
    pixels(&dir.join("icons.bin"), &mut renderer)?;
    let mut shape_file = io::BufWriter::new(File::create(dir.join("shapes.bin"))?);
    for scale in [1.0, 2.0] {
        let mut r = Renderer::offscreen(640.0, 480.0, scale, color(0xff10_151e))?.with_threads(1);
        r.draw(|p| {
            p.rect(Rect::new(10.25, 10.75, 100.5, 50.5), color(0x80ff_6633));
            p.rect_corners(
                Rect::new(140.25, 10.75, 100.5, 50.5),
                [2.0, 16.0, 24.0, 8.0],
                color(0xcc69_b8ff),
                p.bounds(),
            );
            let outline = Stroke::rounded_rect(Rect::new(10.0, 95.0, 120.0, 70.0), 14.0);
            p.stroke(&outline, 2.5, color(0x99ff_ffff), p.bounds());
            p.shadow(
                Rect::new(180.0, 100.0, 100.0, 60.0),
                10.0,
                9.0,
                0.0,
                color(0xaa00_0000),
                None,
            );
            p.rounded(
                Rect::new(180.0, 100.0, 100.0, 60.0),
                10.0,
                color(0xffee_8877),
            );
            p.polygon(
                &[
                    (320.25, 10.5),
                    (420.75, 35.25),
                    (400.5, 100.25),
                    (300.25, 80.75),
                ],
                color(0x9f99_33ff),
                p.bounds(),
            );
            p.rect(Rect::new(10.0, 200.0, 100.0, 80.0), color(0xffff_ffff));
            p.round_corners(
                Rect::new(10.0, 200.0, 100.0, 80.0),
                20.0,
                color(0x8044_6688),
            );
            p.pixels_scaled(
                Rect::new(160.0, 220.0, 116.0, 63.0),
                2,
                2,
                &[
                    255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 64, 255, 255, 255, 255,
                ],
                p.bounds(),
            );
            p.within(Rect::new(300.5, 200.5, 40.5, 40.5), |p| {
                p.rounded(
                    Rect::new(280.0, 190.0, 100.0, 100.0),
                    10.0,
                    color(0x88aa_ddff),
                )
            });
        });
        let snapshot = r.snapshot().ok_or("no shape snapshot")?;
        for pixel in &snapshot.pixels {
            shape_file.write_all(&pixel.to_le_bytes())?;
        }
    }
    shape_file.flush()?;
    let mut layer_file = File::create(dir.join("layers.bin"))?;
    for scale in [1.0, 2.0] {
        let mut r = Renderer::offscreen(320.0, 240.0, scale, color(0xff10151e))?.with_threads(1);
        r.draw(|p| {
            p.checker(Rect::new(0.0, 0.0, 320.0, 240.0), 9.0, (color(0xff334455), color(0xff778899)), p.bounds());
            p.rounded(Rect::new(20.0, 20.0, 120.0, 80.0), 12.0, color(0xff69b8ff));
            p.rect(Rect::new(30.0, 40.0, 90.0, 25.0), color(0x99ff6600));
            let saved = p.capture(Rect::new(20.0, 20.0, 120.0, 80.0));
            p.rect(Rect::new(20.0, 20.0, 120.0, 80.0), color(0xff223344));
            p.blend(&saved, 12.0, 0.63, 0.87);
            let page = p.capture(Rect::new(160.25, 30.75, 120.5, 90.25));
            p.rect(Rect::new(150.0, 20.0, 150.0, 120.0), color(0xff000000));
            p.restore(&page, color(0x99772211));
            let saved = p.capture(Rect::new(-15.0, 150.0, 180.0, 110.0));
            p.rect(Rect::new(0.0, 150.0, 165.0, 90.0), color(0xff445566));
            p.blend(&saved, 8.0, 0.5, 1.0);
        });
        for pixel in &r.snapshot().ok_or("no layer snapshot")?.pixels { layer_file.write_all(&pixel.to_le_bytes())?; }
    }
    let mut transparent = File::create(dir.join("transparent.bin"))?;
    for scale in [1.0, 2.0] {
        let mut r = Renderer::offscreen(128.0, 96.0, scale, color(0xff000000))?.with_threads(1);
        let image = r.draw_transparent(128.0, 96.0, |p| {
            p.rounded(Rect::new(4.0, 5.0, 50.0, 35.0), 7.0, color(0x8069b8ff));
            p.rect(Rect::new(20.0, 15.0, 50.0, 25.0), color(0x99ff7733));
            p.stroke(&[Stroke::Line(10.0, 60.0, 90.0, 70.0), Stroke::Circle(85.0, 30.0, 12.0)], 3.0, color(0xbfedf4fa), p.bounds());
        });
        for pixel in &image.pixels { transparent.write_all(&pixel.to_le_bytes())?; }
    }
    let mut wall_file = File::create(dir.join("wallpaper.bin"))?;
    let rgba: Vec<u8> = (0..7*3).flat_map(|i| [(i*37) as u8,(i*71) as u8,(i*113) as u8,(i*17) as u8]).collect();
    for scale in [1.0, 1.5, 2.0] {
        for fit in [WallpaperFit::Fill, WallpaperFit::Fit, WallpaperFit::Stretch, WallpaperFit::Tile] {
            for opacity in [0.0, 0.43, 1.0] {
                let mut r = Renderer::offscreen(80.0, 64.0, scale, color(0xff102030))?.with_threads(1);
                r.set_wallpaper(Wallpaper::new(7,3,&rgba,opacity,fit).map(std::sync::Arc::new));
                r.draw(|p| {
                    p.rect(Rect::new(0.0,0.0,80.0,64.0),color(0xff102030));
                    p.surface(Rect::new(-2.0,3.0,45.0,30.0),color(0xffcadbea));
                    p.surface_clipped(Rect::new(20.5,19.5,53.0,41.0),8.0,color(0xff2a4b7c),Rect::new(26.0,22.0,44.0,35.0));
                });
                for pixel in &r.snapshot().ok_or("no wallpaper snapshot")?.pixels { wall_file.write_all(&pixel.to_le_bytes())?; }
            }
        }
    }
    let mut theme_file = File::create(dir.join("theme.tsv"))?;
    for dark in 0..2 {
        for (base, palette) in [cpui::BaseColor::Neutral,cpui::BaseColor::Stone,cpui::BaseColor::Zinc,cpui::BaseColor::Gray,cpui::BaseColor::Slate].into_iter().enumerate() {
            for accent in 0..3 {
                let mut t = (if dark == 0 {Theme::light()} else {Theme::dark()}).with_base_color(palette);
                if accent != 0 {t=t.with_accent(Color::hex(if accent==1 {0x16a34a} else {0xfdea35}));}
                write!(theme_file,"C\t{dark}\t{base}\t{accent}")?;
                write!(theme_file,"\t{:08x}",argb(t.background))?;
                write!(theme_file,"\t{:08x}",argb(t.foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.surface))?;
                write!(theme_file,"\t{:08x}",argb(t.muted))?;
                write!(theme_file,"\t{:08x}",argb(t.muted_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.border))?;
                write!(theme_file,"\t{:08x}",argb(t.border_strong))?;
                write!(theme_file,"\t{:08x}",argb(t.accent))?;
                write!(theme_file,"\t{:08x}",argb(t.accent_hover))?;
                write!(theme_file,"\t{:08x}",argb(t.accent_active))?;
                write!(theme_file,"\t{:08x}",argb(t.accent_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.secondary))?;
                write!(theme_file,"\t{:08x}",argb(t.secondary_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.danger))?;
                write!(theme_file,"\t{:08x}",argb(t.danger_hover))?;
                write!(theme_file,"\t{:08x}",argb(t.danger_active))?;
                write!(theme_file,"\t{:08x}",argb(t.danger_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.success))?;
                write!(theme_file,"\t{:08x}",argb(t.success_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.warning))?;
                write!(theme_file,"\t{:08x}",argb(t.warning_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.ring))?;
                write!(theme_file,"\t{:08x}",argb(t.shadow))?;
                write!(theme_file,"\t{:08x}",argb(t.scrim))?;
                write!(theme_file,"\t{:08x}",argb(t.tooltip))?;
                write!(theme_file,"\t{:08x}",argb(t.tooltip_foreground))?;
                write!(theme_file,"\t{:08x}",argb(t.selection))?;
                writeln!(theme_file)?;
            }
        }
    }
    for size in [10.0,13.0,14.0,16.0,24.0,17.3] {
        for scale in [0.5,0.85,1.0,1.25,1.5,2.25,3.0] {
            for compact in 0..2 {
                let mut t=Theme::light().with_font_size(size).with_text_scale(scale);
                if compact==1 {t=t.compact();}
                write!(theme_file,"S\t{size}\t{scale}\t{compact}")?;
                write!(theme_file,"\t{:.9}",t.font_size)?;
                write!(theme_file,"\t{:.9}",t.font_size_sm)?;
                write!(theme_file,"\t{:.9}",t.font_size_heading)?;
                write!(theme_file,"\t{:.9}",t.font_size_title)?;
                write!(theme_file,"\t{:.9}",t.text_scale)?;
                write!(theme_file,"\t{:.9}",t.radius_sm)?;
                write!(theme_file,"\t{:.9}",t.radius)?;
                write!(theme_file,"\t{:.9}",t.radius_lg)?;
                write!(theme_file,"\t{:.9}",t.control_height_sm)?;
                write!(theme_file,"\t{:.9}",t.control_height)?;
                write!(theme_file,"\t{:.9}",t.control_height_lg)?;
                write!(theme_file,"\t{:.9}",t.row_height)?;
                write!(theme_file,"\t{:.9}",t.spacing)?;
                write!(theme_file,"\t{:.9}",t.motion)?;
                write!(theme_file,"\t{:.9}",t.disabled_opacity)?;
                writeln!(theme_file,"\t{:.9}",t.text_size(20))?;
            }
        }
    }
    let mut notifications = File::create(dir.join("notifications.tsv"))?;
    let alphabet=["a","Z","-","_","#","&","<",">","\"","'","\t","\n","\r","\u{1}","\u{fffe}","\u{ffff}","😀","س","台"];
    let mut seed=0x2537u32;
    for case in 0..256 {
        let mut key=String::new();
        for _ in 0..case {seed=seed.wrapping_mul(1664525).wrapping_add(1013904223);key.push_str(alphabet[seed as usize % alphabet.len()]);}
        let title=format!("Title {case}: {key}");let body=if case%3==0 {None} else {Some(format!("Body: {key}"))};let silent=case%2==0;
        let notification=Notification{title:title.clone(),body:body.clone(),silent};
        writeln!(notifications,"X\t{}\t{}\t{}\t{}\t{}\t{}\t{}",if key.is_empty(){"-".to_owned()}else{hex_string(&key)},hex_string(&title),body.as_ref().map(|x|hex_string(x)).unwrap_or_else(||"~".to_owned()),if silent{1}else{0},hex_string(&notification_toast::xml(&key,&notification)),hex_string(&notification_toast::tag(&key)),hex_string(&notification_toast::app_id(&key)))?;
    }
    let mut out = io::BufWriter::new(File::create(dir.join("core.tsv"))?);
    let mut seed = 1234567u32;
    for _ in 0..2000 {
        seed = seed.wrapping_mul(1664525).wrapping_add(1013904223);
        let year = 1 + (seed % 9999) as i32;
        let month = (1 + (seed / 10000) % 12) as u8;
        let day = (1 + (seed / 1000000) % 28) as u8;
        let d = Date::new(year, month, day).ok_or("invalid generated date")?;
        let days = (seed % 200001) as i64 - 100000;
        let months = (seed % 24001) as i32 - 12000;
        writeln!(
            out,
            "D\t{year}\t{month}\t{day}\t{days}\t{months}\t{}\t{}\t{}",
            d.weekday(),
            d.add_days(days),
            d.add_months(months)
        )?;
    }
    let easings = [
        Easing::Linear,
        Easing::EaseIn,
        Easing::EaseOut,
        Easing::EaseInOut,
        Easing::CubicBezier(0.25, 0.1, 0.25, 1.0),
        Easing::CubicBezier(1.0, 0.0, 0.0, 1.0),
        Easing::CubicBezier(0.34, 1.56, 0.64, 1.0),
    ];
    for (i, curve) in easings.iter().enumerate() {
        for step in -10..=110 {
            let t = step as f32 / 100.0;
            writeln!(out, "E\t{i}\t{t:.9}\t{:.9}", curve.at(t))?;
        }
    }
    out.flush()?;
    let mut layouts = File::create(dir.join("layout.tsv"))?;
    for mode in 0..2 {
        let mut target = Offscreen::new(300.0, 200.0, 1.0)?;
        let mut ctx = Context::new(Theme::dark());
        let mut app = LayoutProbe {
            mode,
            rects: Vec::new(),
        };
        for _ in 0..3 {
            ctx.frame(&mut target, &mut app);
        }
        for (i, r) in app.rects.iter().enumerate() {
            writeln!(layouts, "{mode}\t{i}\t{}\t{}\t{}\t{}", r.x, r.y, r.w, r.h)?;
        }
    }
    println!(
        "Wrote {} original-library icon references and core numerical cases",
        IconName::ALL.len()
    );
    Ok(())
}
