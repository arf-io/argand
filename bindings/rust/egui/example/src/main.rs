//! A window of egui with an Argand scene in it, and a word each way: egui's
//! slider moves the tide in the scene, and the scene's button counts in egui.
//!
//!     cargo run --release                         with wgpu
//!     cargo run --release --no-default-features --features glow
//!     ... -- --picture FILE.png                   take a picture and close
//!     ... -- SCENE.json                           a scene of your own: an array of commands

use argand_egui::argand::{raw, Scene, SceneOp, SceneOptions};
use argand_egui::{Error, Options, Panel};
use eframe::egui;
use std::cell::Cell;
use std::rc::Rc;
use std::sync::{Arc, Mutex};

struct Window {
    panel: Panel<Scene>,
    tide: u32,
    bottles: Rc<Cell<u32>>,
    own: bool,
    said: String,
    picture: Option<String>,
    frames: u32,
    shot: Arc<Mutex<Option<Arc<egui::ColorImage>>>>,
}

impl eframe::App for Window {
    fn ui(&mut self, ui: &mut egui::Ui, _: &mut eframe::Frame) {
        egui::Panel::left("egui").default_size(210.0).show(ui, |ui| {
            ui.add_space(8.0);
            ui.heading("This side is egui");
            ui.add_space(8.0);
            if ui.add(egui::Slider::new(&mut self.tide, 0..=100).text("tide")).changed() && !self.own {
                let set = format!(r#"{{"op":"set","path":"/tide","value":{}}}"#, self.tide);
                if let Err(error) = self.panel.source_mut().command(&set) {
                    self.said = error.to_string();
                }
            }
            ui.label(format!("bottles thrown: {}", self.bottles.get()));
            ui.separator();
            let options = &mut self.panel.options;
            ui.add(egui::Slider::new(&mut options.font.size, 8.0..=32.0).text("letters"));
            ui.checkbox(&mut options.tab, "Tab goes through the scene");
            ui.checkbox(&mut options.reduced_motion, "less motion");
            ui.checkbox(&mut options.view_only, "only look");
            ui.separator();
            ui.label("Tab goes from here into the scene, through it, and on. Enter presses.");
            ui.colored_label(egui::Color32::LIGHT_RED, &self.said);
        });
        egui::CentralPanel::default().frame(egui::Frame::NONE).show(ui, |ui| self.panel.show(ui));
        if let Some(error) = self.panel.take_error() {
            self.said = error.to_string();
        }
        self.take_picture(ui.ctx());
    }
}

impl Window {
    /// For `--picture`: wait until everything stands, then ask the window for what it shows.
    fn take_picture(&mut self, ctx: &egui::Context) {
        let Some(file) = &self.picture else { return };
        self.frames += 1;
        ctx.request_repaint();
        if self.frames == 40 {
            let shot = self.shot.clone();
            ctx.request_screenshot(move |image| *shot.lock().unwrap() = Some(image));
        }
        let shot = self.shot.lock().unwrap().take();
        let late = self.frames > 600;
        if let Some(image) = shot {
            if let Err(error) = write_png(file, &image) {
                eprintln!("{file}: {error}");
                std::process::exit(1);
            }
            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
        } else if late {
            eprintln!("the window gave no picture");
            std::process::exit(1);
        }
    }
}

fn write_png(file: &str, image: &egui::ColorImage) -> Result<(), Error> {
    let out = std::io::BufWriter::new(std::fs::File::create(file)?);
    let mut png = png::Encoder::new(out, image.width() as u32, image.height() as u32);
    png.set_color(png::ColorType::Rgba);
    png.set_depth(png::BitDepth::Eight);
    let bytes: Vec<u8> = image.pixels().iter().flat_map(|pixel| pixel.to_array()).collect();
    png.write_header()?.write_image_data(&bytes)?;
    Ok(())
}

fn main() -> Result<(), Error> {
    let (mut picture, mut own) = (None, None);
    let mut words = std::env::args().skip(1);
    while let Some(word) = words.next() {
        match word.as_str() {
            "--picture" => picture = Some(words.next().ok_or("--picture FILE.png")?),
            file => own = Some(file.to_owned()),
        }
    }
    let mut scene = Scene::new(SceneOptions::default())?;
    scene.register_stock()?;
    // A word of the program's own: the scene's rule says it when the button is pressed.
    let bottles = Rc::new(Cell::new(0));
    let count = Rc::clone(&bottles);
    scene.register_op(SceneOp::new("throw-bottle", raw::ARGAND_SCENE_OP_COMMAND, vec![], move |_, _| {
        count.set(count.get() + 1);
        Ok(())
    }))?;
    match &own {
        Some(file) => scene.command(&std::fs::read_to_string(file)?)?,
        None => scene.command(include_str!("bay.json"))?,
    }
    let window = Window {
        panel: Panel::new(scene, Options { name: "The bay".to_owned(), ..Options::default() }),
        tide: 62,
        bottles,
        own: own.is_some(),
        said: String::new(),
        picture,
        frames: 0,
        shot: Arc::default(),
    };
    let look = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_inner_size([960.0, 540.0]),
        ..Default::default()
    };
    eframe::run_native("Argand in egui", look, Box::new(|_| Ok(Box::new(window))))?;
    Ok(())
}
