'use strict';
// Service worker: keeps the page files so the app opens (and shows its own "cannot reach the server" message) without a network.
// The data itself (/api/...) is never stored: it always comes live from the server.
const CACHE = 'campus-parking-v1';
const SHELL = ['/', '/app.js', '/theme.js', '/style.css', '/logo.png', '/manifest.webmanifest', '/icon-192.png', '/icon-512.png'];

self.addEventListener('install', (event) => {
  event.waitUntil(caches.open(CACHE).then((cache) => cache.addAll(SHELL)).then(() => self.skipWaiting()));
});
self.addEventListener('activate', (event) => {
  event.waitUntil(caches.keys().then((names) => Promise.all(names.filter((n) => n !== CACHE).map((n) => caches.delete(n)))).then(() => self.clients.claim()));
});
// Network first (a new version of the page arrives at once), the saved copy only when the network fails.
self.addEventListener('fetch', (event) => {
  const request = event.request;
  const url = new URL(request.url);
  if (request.method !== 'GET' || url.origin !== self.location.origin || url.pathname.startsWith('/api/')) return;
  event.respondWith(fetch(request).then((response) => {
    if (response.ok && SHELL.includes(url.pathname)) { const copy = response.clone(); caches.open(CACHE).then((cache) => cache.put(request, copy)); }
    return response;
  }).catch(() => caches.match(request).then((saved) => saved || caches.match('/'))));
});
