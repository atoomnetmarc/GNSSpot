// Keeps the settings partition (NVS) of the firmware in the localStorage of the browser.

const KEY = "gnsspot-nvs";

/** The saved partition, or null when there is none. */
export function loadSettings() {
  try {
    const saved = localStorage.getItem(KEY);
    return saved && Uint8Array.from(atob(saved), (char) => char.charCodeAt(0));
  } catch (error) {
    console.warn("Cannot read the saved settings", error);
    return null;
  }
}

export function saveSettings(nvs) {
  try {
    localStorage.setItem(KEY, btoa(Array.from(nvs, (byte) => String.fromCharCode(byte)).join("")));
  } catch (error) {
    console.warn("Cannot save the settings", error);
  }
}

export function clearSettings() {
  localStorage.removeItem(KEY);
}
