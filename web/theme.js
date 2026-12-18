'use strict';
// Runs before the page is drawn, so there is no light flash when dark mode is chosen (or the device is in dark mode).
(function () {
  let saved = '';
  try { saved = localStorage.getItem('campusTheme') || ''; } catch (error) { /* storage blocked: follow the device */ }
  const dark = saved === 'dark' || (saved !== 'light' && window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches);
  document.documentElement.dataset.theme = dark ? 'dark' : 'light';
})();
