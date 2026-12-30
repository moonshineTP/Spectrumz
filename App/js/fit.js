/**
 * @file fit.js
 * @brief Keeps the App on one screen. The three-column layout needs 1280 x 640 CSS pixels; a
 *        smaller window (browser zoom, a side panel, a bookmarks bar) gets the same layout scaled
 *        down, instead of a long page. style.css draws it under :root.fit.
 */

const NEED = { w: 1280, h: 640 };   // the smallest page the one-screen layout fits
const SHORT = 720;                  // below this height its rows close up
const NARROW = 960;                 // up to this width style.css stacks the page for small screens
const SMALLEST = 0.7;               // below this scale the text is too small: the page scrolls

/**
 * How the page fits a window.
 * @param {number} w window width, CSS px
 * @param {number} h window height, CSS px
 * @returns {{fit: boolean, short: boolean, scale: number, w: number, h: number}} whether one screen
 *          is possible, the scale, and the page's own size before scaling
 */
export function fitOf(w, h) {
  const scale = Math.min(w / NEED.w, h / NEED.h, 1);
  if (w <= NARROW || scale < SMALLEST) return { fit: false, short: false, scale: 1, w, h };
  return { fit: true, short: h / scale < SHORT, scale, w: w / scale, h: h / scale };
}

/** Applies fitOf to the page: two classes and three custom properties on the root element. */
function apply() {
  const root = document.documentElement, f = fitOf(innerWidth, innerHeight);
  root.classList.toggle('fit', f.fit);
  root.classList.toggle('short', f.short);
  root.style.setProperty('--fit', f.scale);
  root.style.setProperty('--page-w', `${f.w}px`);
  root.style.setProperty('--page-h', `${f.h}px`);
}

// Node tests import fitOf alone
if (typeof document !== 'undefined') {
  apply();
  addEventListener('resize', apply);
}
