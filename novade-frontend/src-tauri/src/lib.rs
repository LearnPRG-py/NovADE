// Learn more about Tauri commands at https://tauri.app/develop/calling-rust/
#[tauri::command]
fn greet(name: &str) -> String {
    format!("Hello, {}! You've been greeted from Rust!", name)
}

use std::process::Command;

#[tauri::command]
fn run_compiler(source: String) -> Result<String, String> {
    let rocket_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../Rocket++");
    std::fs::write(rocket_dir.join("test.rpp"), source).map_err(|e| e.to_string())?;
    let output = Command::new(rocket_dir.join("test"))
        .arg("--no-sim")
        .current_dir(&rocket_dir)
        .output()
        .map_err(|e| e.to_string())?;

    let stdout = String::from_utf8_lossy(&output.stdout).to_string();
    let stderr = String::from_utf8_lossy(&output.stderr).to_string();

    if output.status.success() {
        Ok(stdout)
    } else {
        Err(format!("{}\n{}", stdout, stderr))
    }
}

#[tauri::command]
fn run_simulation(flags: String) -> bool {
    let rocket_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../Rocket++");
    let output = Command::new(rocket_dir.join("test"))
        .args(flags.split_whitespace())
        .current_dir(&rocket_dir)
        .output()
        .map_err(|e| e.to_string());

    return true;
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_opener::init())
        .invoke_handler(tauri::generate_handler![
            greet,
            run_compiler,
            run_simulation
        ])
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}
