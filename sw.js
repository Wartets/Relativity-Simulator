const CACHE_NAME = "docs-offline-v4";
const SHELL_ASSETS = [
	"./",
	"index.html",
	"404.html",
	"manifest.webmanifest",
	"resources/icon.png",
	"resources/cluster_worker.png",
	"resources/headless_exporter.png",
	"assets/site/css/style.css",
	"assets/site/js/app.js",
	"assets/site/js/icons.js",
	"assets/site/js/docsLoader.js",
	"assets/site/js/docSearch.js",
	"assets/site/js/markdown.js",
	"assets/site/js/syntaxHighlighter.js",
	"assets/site/js/dependenciesView.js",
	"assets/site/js/graphRenderer.js",
	"assets/site/js/mediaView.js",
	"assets/site/js/downloadsView.js",
	"https://cdn.jsdelivr.net/npm/katex@0.16.11/dist/katex.min.css",
	"https://cdn.jsdelivr.net/npm/katex@0.16.11/dist/katex.min.js",
	"https://cdn.jsdelivr.net/npm/marked@12.0.2/marked.min.js"
];

self.addEventListener("message", (event) => {
	if (event.data && event.data.type === "SKIP_WAITING") {
		self.skipWaiting();
	}
});

self.addEventListener("install", (event) => {
	event.waitUntil(
		caches.open(CACHE_NAME).then((cache) => {
			return Promise.allSettled(
				SHELL_ASSETS.map((url) => cache.add(url))
			);
		})
	);
});

self.addEventListener("activate", (event) => {
	event.waitUntil(
		caches.keys().then((keys) => {
			return Promise.all(
				keys.filter((k) => k !== CACHE_NAME).map((k) => caches.delete(k))
			);
		}).then(() => self.clients.claim())
	);
});

function isCdnFontOrStyle(url) {
	return url.hostname === "cdn.jsdelivr.net";
}

function isDocumentOrData(url) {
	const p = url.pathname.toLowerCase();
	return p.endsWith(".md") || p.endsWith(".txt") || p.endsWith(".json") || p.endsWith("/license") || p.endsWith("/licence");
}

function isMediaAsset(url) {
	const p = url.pathname.toLowerCase();
	return p.endsWith(".png") || p.endsWith(".gif") || p.endsWith(".jpg") || p.endsWith(".jpeg") || p.endsWith(".webp") || p.endsWith(".svg") || p.endsWith(".mp4") || p.endsWith(".webm");
}

self.addEventListener("fetch", (event) => {
	const req = event.request;
	if (req.method !== "GET") {
		return;
	}
	const url = new URL(req.url);
	if (url.protocol !== "http:" && url.protocol !== "https:") {
		return;
	}

	if (isCdnFontOrStyle(url)) {
		event.respondWith(
			caches.match(req).then((cached) => {
				if (cached) {
					return cached;
				}
				return fetch(req).then((res) => {
					if (res && (res.ok || res.type === "opaque")) {
						const copy = res.clone();
						caches.open(CACHE_NAME).then((cache) => cache.put(req, copy));
					}
					return res;
				});
			})
		);
		return;
	}

	if (url.origin !== self.location.origin) {
		return;
	}

	if (isDocumentOrData(url) || req.mode === "navigate") {
		event.respondWith(
			fetch(req).then((res) => {
				if (res && res.ok) {
					const copy = res.clone();
					caches.open(CACHE_NAME).then((cache) => cache.put(req, copy));
				}
				return res;
			}).catch(() => {
				return caches.match(req).then((cached) => {
					if (cached) {
						return cached;
					}
					if (req.mode === "navigate") {
						return caches.match("index.html");
					}
					return new Response("Offline", { status: 503, statusText: "Offline" });
				});
			})
		);
		return;
	}

	event.respondWith(
		caches.match(req).then((cached) => {
			const networkFetch = fetch(req).then((res) => {
				if (res && res.ok) {
					const ct = (res.headers.get("content-type") || "").toLowerCase();
					const cl = Number(res.headers.get("content-length") || 0);
					const isLfsPointer = isMediaAsset(url) && (ct.startsWith("text/plain") || (cl > 0 && cl < 512));
					if (!isLfsPointer) {
						const copy = res.clone();
						caches.open(CACHE_NAME).then((cache) => cache.put(req, copy));
					}
				}
				return res;
			}).catch(() => cached || new Response("Offline", { status: 503, statusText: "Offline" }));
			return cached || networkFetch;
		})
	);
});
