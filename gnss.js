// Dummy GNSS receiver: NMEA sentences for a fixed position with the drift of a real receiver.

// Same position as the dox-free mode in firmware/lib/StatusCollector
const POSITION = { latitude: 52.133438, longitude: 6.006702, altitude: 42 };
const METERS_PER_DEGREE = 111320;

/** Slow drift between -1 and 1. `phase` makes each value drift on its own. */
function drift(seconds, phase) {
  return (Math.sin(seconds / 47 + phase) + Math.sin(seconds / 19 + 2 * phase) + Math.sin(seconds / 7 + 3 * phase)) / 3;
}

function sentence(body) {
  let checksum = 0;
  for (const char of body) checksum ^= char.charCodeAt(0);
  return `$${body}*${checksum.toString(16).toUpperCase().padStart(2, "0")}`;
}

/** Format degrees as NMEA (d)ddmm.mmmmm plus hemisphere. */
function coordinate(degrees, degreeDigits, [positive, negative]) {
  // Count in 1/100000 minute, so that rounding never gives 60 minutes
  const units = Math.round(Math.abs(degrees) * 60 * 1e5);
  const whole = String(Math.floor(units / 6e6)).padStart(degreeDigits, "0");
  const minutes = ((units % 6e6) / 1e5).toFixed(5).padStart(8, "0");
  return `${whole}${minutes},${degrees < 0 ? negative : positive}`;
}

/** The sentences of one second. `date` is the UTC time of the fix. */
export function nmeaSentences(date) {
  const seconds = date.getTime() / 1000;
  const latitude = POSITION.latitude + (2.5 * drift(seconds, 1)) / METERS_PER_DEGREE;
  const longitude =
    POSITION.longitude +
    (2 * drift(seconds, 2)) / (METERS_PER_DEGREE * Math.cos((POSITION.latitude * Math.PI) / 180));
  const altitude = POSITION.altitude + 4 * drift(seconds, 3);
  const satellites = 11 + Math.round(drift(seconds, 4));
  const hdop = (0.8 - 0.1 * drift(seconds, 4)).toFixed(2);

  const iso = date.toISOString(); // 2026-01-31T12:34:56.000Z
  const time = `${iso.slice(11, 19).replaceAll(":", "")}.00`;
  const day = iso.slice(8, 10) + iso.slice(5, 7) + iso.slice(2, 4);
  const position = `${coordinate(latitude, 2, "NS")},${coordinate(longitude, 3, "EW")}`;
  const usedSatellites = Array.from({ length: 12 }, (_, i) =>
    i < satellites ? String(i + 1).padStart(2, "0") : "");

  return [
    `GNRMC,${time},A,${position},0.010,,${day},,,A`,
    `GNGGA,${time},${position},1,${String(satellites).padStart(2, "0")},${hdop},${altitude.toFixed(1)},M,47.0,M,,`,
    `GNGSA,A,3,${usedSatellites.join(",")},1.60,${hdop},1.30`,
  ].map(sentence);
}
