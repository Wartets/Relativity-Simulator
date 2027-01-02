import { fetchTextFile, fetchJsonFile } from "./docsLoader.js";
import { escapeHtml, normalizePath } from "./markdown.js";

const IMAGE_EXTENSIONS = new Set(["png", "gif", "jpg", "jpeg", "webp", "svg"]);
const VIDEO_EXTENSIONS = new Set(["mp4", "webm"]);
const MEDIA_EXTENSIONS = new Set([...IMAGE_EXTENSIONS, ...VIDEO_EXTENSIONS]);

function getExtension(path) {
	const idx = path.lastIndexOf(".");
	return idx >= 0 ? path.slice(idx + 1).toLowerCase() : "";
}

function formatBytes(bytes) {
	if (!Number.isFinite(bytes) || bytes <= 0) {
		return "-";
	}
	if (bytes < 1024) {
		return `${bytes} B`;
	}
	if (bytes < 1048576) {
		return `${(bytes / 1024).toFixed(1)} KB`;
	}
	return `${(bytes / 1048576).toFixed(2)} MB`;
}

function gcd(a, b) {
	let x = Math.abs(a);
	let y = Math.abs(b);
	while (y) {
		const t = y;
		y = x % y;
		x = t;
	}
	return x || 1;
}

function formatAspect(w, h) {
	if (!w || !h) {
		return "-";
	}
	const g = gcd(w, h);
	const rw = w / g;
	const rh = h / g;
	if (rw <= 32 && rh <= 32) {
		return `${rw}:${rh}`;
	}
	return `${(w / h).toFixed(2)}:1`;
}

function parsePngMetadata(bytes) {
	const meta = {};
	if (bytes.length < 26) {
		return meta;
	}
	if (bytes[0] !== 0x89 || bytes[1] !== 0x50 || bytes[2] !== 0x4E || bytes[3] !== 0x47) {
		return meta;
	}
	const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
	const colorTypes = { 0: "Grayscale", 2: "RGB", 3: "Indexed", 4: "Gray+Alpha", 6: "RGBA" };
	const textChunks = {};
	let offset = 8;
	while (offset + 12 <= bytes.length) {
		const len = dv.getUint32(offset);
		const type = String.fromCharCode(bytes[offset + 4], bytes[offset + 5], bytes[offset + 6], bytes[offset + 7]);
		const dataStart = offset + 8;
		if (dataStart + len > bytes.length) {
			break;
		}
		if (type === "IHDR" && len >= 13) {
			meta.bitDepth = bytes[dataStart + 8];
			meta.colorType = colorTypes[bytes[dataStart + 9]] || `Type ${bytes[dataStart + 9]}`;
			meta.interlaced = bytes[dataStart + 12] === 1;
		} else if (type === "tEXt" && len > 0) {
			const slice = bytes.subarray(dataStart, dataStart + len);
			const nullIdx = slice.indexOf(0);
			if (nullIdx > 0) {
				const key = new TextDecoder("latin1").decode(slice.subarray(0, nullIdx));
				const val = new TextDecoder("latin1").decode(slice.subarray(nullIdx + 1));
				textChunks[key] = val;
			}
		} else if (type === "IEND") {
			break;
		}
		offset = dataStart + len + 4;
	}
	if (Object.keys(textChunks).length > 0) {
		meta.text = textChunks;
	}
	return meta;
}

function parseGifMetadata(bytes) {
	const meta = {};
	if (bytes.length < 13) {
		return meta;
	}
	const header = String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5]);
	if (!header.startsWith("GIF")) {
		return meta;
	}
	meta.version = header;
	const packed = bytes[10];
	const hasGct = (packed & 0x80) !== 0;
	const gctSize = hasGct ? (1 << ((packed & 0x07) + 1)) : 0;
	meta.paletteColors = gctSize;

	let offset = 13 + (hasGct ? gctSize * 3 : 0);
	let frames = 0;
	let totalDelayCs = 0;
	let lastDelayCs = 0;

	while (offset < bytes.length) {
		const blockId = bytes[offset];
		offset += 1;
		if (blockId === 0x3B) {
			break;
		}
		if (blockId === 0x2C) {
			if (offset + 9 > bytes.length) {
				break;
			}
			frames += 1;
			totalDelayCs += lastDelayCs;
			lastDelayCs = 0;
			const lPacked = bytes[offset + 8];
			offset += 9;
			if ((lPacked & 0x80) !== 0) {
				offset += (1 << ((lPacked & 0x07) + 1)) * 3;
			}
			offset += 1;
			while (offset < bytes.length) {
				const subLen = bytes[offset];
				offset += 1;
				if (subLen === 0) {
					break;
				}
				offset += subLen;
			}
		} else if (blockId === 0x21) {
			if (offset >= bytes.length) {
				break;
			}
			const label = bytes[offset];
			offset += 1;
			if (label === 0xF9 && offset + 5 <= bytes.length && bytes[offset] === 4) {
				lastDelayCs = bytes[offset + 2] | (bytes[offset + 3] << 8);
			}
			while (offset < bytes.length) {
				const subLen = bytes[offset];
				offset += 1;
				if (subLen === 0) {
					break;
				}
				offset += subLen;
			}
		} else {
			break;
		}
	}
	meta.frames = frames;
	meta.durationMs = totalDelayCs * 10;
	return meta;
}

function parseJpegMetadata(bytes) {
	const meta = {};
	if (bytes.length < 4 || bytes[0] !== 0xFF || bytes[1] !== 0xD8) {
		return meta;
	}
	let offset = 2;
	while (offset + 4 < bytes.length) {
		if (bytes[offset] !== 0xFF) {
			break;
		}
		const marker = bytes[offset + 1];
		if (marker === 0xDA || marker === 0xD9) {
			break;
		}
		const segLen = (bytes[offset + 2] << 8) | bytes[offset + 3];
		if (segLen < 2 || offset + 2 + segLen > bytes.length) {
			break;
		}
		if ((marker >= 0xC0 && marker <= 0xC3) && segLen >= 8) {
			meta.bitDepth = bytes[offset + 4];
			meta.components = bytes[offset + 9];
			meta.progressive = marker === 0xC2;
			break;
		}
		offset += 2 + segLen;
	}
	return meta;
}

function parseWebpMetadata(bytes) {
	const meta = {};
	if (bytes.length < 16) {
		return meta;
	}
	const riff = String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]);
	const webp = String.fromCharCode(bytes[8], bytes[9], bytes[10], bytes[11]);
	if (riff !== "RIFF" || webp !== "WEBP") {
		return meta;
	}
	const chunk = String.fromCharCode(bytes[12], bytes[13], bytes[14], bytes[15]);
	meta.codec = chunk.trim();
	if (chunk === "VP8X" && bytes.length >= 21) {
		const flags = bytes[20];
		meta.alpha = (flags & 0x10) !== 0;
		meta.animated = (flags & 0x02) !== 0;
	}
	return meta;
}

function parseBinaryMediaMetadata(ext, bytes) {
	if (ext === "png") { return parsePngMetadata(bytes); }
	if (ext === "gif") { return parseGifMetadata(bytes); }
	if (ext === "jpg" || ext === "jpeg") { return parseJpegMetadata(bytes); }
	if (ext === "webp") { return parseWebpMetadata(bytes); }
	return {};
}

function computeAverageColor(source) {
	try {
		const sample = document.createElement("canvas");
		sample.width = 16;
		sample.height = 16;
		const ctx = sample.getContext("2d", { willReadFrequently: true });
		if (!ctx) {
			return "#000000";
		}
		ctx.fillStyle = "#000000";
		ctx.fillRect(0, 0, 16, 16);
		ctx.drawImage(source, 0, 0, 16, 16);
		const data = ctx.getImageData(0, 0, 16, 16).data;
		let rSum = 0;
		let gSum = 0;
		let bSum = 0;
		const count = data.length / 4;
		for (let i = 0; i < data.length; i += 4) {
			rSum += data[i];
			gSum += data[i + 1];
			bSum += data[i + 2];
		}
		if (count <= 0) {
			return "#000000";
		}
		const r = Math.round(rSum / count);
		const g = Math.round(gSum / count);
		const b = Math.round(bSum / count);
		return `rgb(${r}, ${g}, ${b})`;
	} catch {
		return "#000000";
	}
}

function formatMetaSummary(item) {
	const parts = [];
	if (item.width && item.height) {
		parts.push(`${item.width}x${item.height}`);
		parts.push(formatAspect(item.width, item.height));
	}
	if (item.meta) {
		if (item.meta.colorType) {
			parts.push(`${item.meta.colorType} ${item.meta.bitDepth || 8}b`);
		}
		if (item.meta.frames > 1) {
			parts.push(`${item.meta.frames} frames (${(item.meta.durationMs / 1000).toFixed(1)}s)`);
		}
		if (item.meta.codec) {
			parts.push(item.meta.codec);
		}
	}
	return parts.join(" | ");
}

function extractMediaPathsFromMarkdown(text) {
	const found = [];
	const mdRegex = /!\[([^\]]*)\]\(([^)\s]+)(?:\s+"[^"]*")?\)/g;
	let m = null;
	while ((m = mdRegex.exec(text)) !== null) {
		found.push({ path: normalizePath(m[2]), alt: m[1].trim() });
	}
	const htmlRegex = /<img\s+[^>]*src=["']([^"']+)["'][^>]*>/gi;
	while ((m = htmlRegex.exec(text)) !== null) {
		const altMatch = m[0].match(/alt=["']([^"']*)["']/i);
		found.push({ path: normalizePath(m[1]), alt: altMatch ? altMatch[1].trim() : "" });
	}
	return found;
}

const MEDIA_PREFS_KEY = "site-media-prefs-v1";

export class MediaController {
	constructor(callbacks = {}) {
		this.onMediaChange = callbacks.onMediaChange || null;
		this.onAnnounce = callbacks.onAnnounce || null;
		this.loaded = false;
		this.items = [];
		this.filteredItems = [];
		this.searchQuery = "";
		this.typeFilter = "";
		this.sortBy = "name-asc";
		this.allGifsPlaying = false;
		this.currentPage = 1;
		this.pageSize = 25;
		this.savedScrollTop = 0;
		this.activeIndex = -1;
		this.standaloneItem = null;
		this.lastMediaPath = "";
		this.lightboxZoom = 1;
		this.lightboxPanX = 0;
		this.lightboxPanY = 0;
		this.lbDragging = false;
		this.lbDragMoved = false;
		this.lbLastX = 0;
		this.lbLastY = 0;
		this.lbTouchStartX = 0;
		this.lbTouchStartY = 0;
		this.lbLastTapTime = 0;
		this.lbPinchDist = 0;
		this.lbPinchMidX = 0;
		this.lbPinchMidY = 0;
		this.isFullscreenFallback = false;
		this.maxConcurrentLoads = 2;
		this.activeLoads = 0;
		this.loadQueue = [];
		this.observer = null;
		this.repoOwnerRepo = null;
		this.repoBranch = "main";

		this.gridEl = document.getElementById("media-grid");
		this.scrollAreaEl = document.querySelector(".media-scroll-area");
		this.searchInput = document.getElementById("media-search");
		this.typeSelect = document.getElementById("media-type-filter");
		this.sortSelect = document.getElementById("media-sort-select");
		this.densitySelect = document.getElementById("media-density-select");
		this.gifToggleAllBtn = document.getElementById("media-gif-toggle-all");
		this.statsEl = document.getElementById("media-toolbar-stats");
		this.loadingEl = document.getElementById("media-loading");
		this.statusBanner = document.getElementById("media-status-banner");
		this.paginationEl = document.getElementById("media-pagination");
		this.pageNavGroupEl = document.getElementById("media-page-nav-group");
		this.pageSizeSelect = document.getElementById("media-page-size");
		this.pagePrevBtn = document.getElementById("media-page-prev");
		this.pageLabelEl = document.getElementById("media-page-label");
		this.pageNextBtn = document.getElementById("media-page-next");
		this.pageSelect = document.getElementById("media-page-select");
		this.pageTotalEl = document.getElementById("media-page-total");

		this.lightboxEl = document.getElementById("media-lightbox");
		this.lightboxStage = document.getElementById("media-lightbox-stage");
		this.lightboxTitle = document.getElementById("media-lightbox-title");
		this.lightboxImg = document.getElementById("media-lightbox-img");
		this.lightboxVideo = document.getElementById("media-lightbox-video");
		this.lightboxImageControls = document.getElementById("media-lightbox-image-controls");
		this.lightboxVideoControls = document.getElementById("media-lightbox-video-controls");
		this.lightboxFramePrev = document.getElementById("media-lightbox-frame-prev");
		this.lightboxFrameNext = document.getElementById("media-lightbox-frame-next");
		this.lightboxSpeed = document.getElementById("media-lightbox-speed");
		this.lightboxMeta = document.getElementById("media-lightbox-meta");
		this.lightboxZoomOut = document.getElementById("media-lightbox-zoom-out");
		this.lightboxZoomReset = document.getElementById("media-lightbox-zoom-reset");
		this.lightboxZoomIn = document.getElementById("media-lightbox-zoom-in");
		this.lightboxFullscreen = document.getElementById("media-lightbox-fullscreen");
		this.lightboxCopyLink = document.getElementById("media-lightbox-copy-link");
		this.lightboxCopy = document.getElementById("media-lightbox-copy");
		this.lightboxDownload = document.getElementById("media-lightbox-download");
		this.lightboxPrev = document.getElementById("media-lightbox-prev");
		this.lightboxNext = document.getElementById("media-lightbox-next");
		this.lightboxClose = document.getElementById("media-lightbox-close");

		this.restorePreferences();
		this.bindEvents();
	}

	async ensureRepoInfo() {
		if (this.repoOwnerRepo) {
			return this.repoOwnerRepo;
		}
		try {
			const depsJson = await fetchJsonFile("docs/dependencies.json");
			const git = depsJson && depsJson.metadata && depsJson.metadata.git;
			if (git) {
				if (git.branch && git.branch !== "HEAD") {
					this.repoBranch = git.branch;
				}
				if (git.remoteUrl) {
					const ghMatch = String(git.remoteUrl).match(/github\.com[:/]([^/]+)\/([^/.\s]+)/i);
					if (ghMatch) {
						this.repoOwnerRepo = `${ghMatch[1]}/${ghMatch[2].replace(/\.git$/i, "")}`;
					}
				}
			}
		} catch {}
		if (!this.repoOwnerRepo && window.location.hostname.endsWith(".github.io")) {
			const owner = window.location.hostname.split(".")[0];
			const parts = window.location.pathname.split("/").filter(Boolean);
			if (owner && parts.length > 0) {
				this.repoOwnerRepo = `${owner}/${parts[0]}`;
			}
		}
		if (!this.repoOwnerRepo) {
			this.repoOwnerRepo = "Wartets/Relativity-Simulator";
		}
		return this.repoOwnerRepo;
	}

	resolveLfsFallbackUrls(relPath) {
		if (!relPath) {
			return [];
		}
		const ownerRepo = this.repoOwnerRepo || "Wartets/Relativity-Simulator";
		const branch = this.repoBranch || "main";
		const clean = normalizePath(relPath);
		const encoded = clean.split("/").map(encodeURIComponent).join("/");
		const encodedBranch = encodeURIComponent(branch);
		return [
			`https://media.githubusercontent.com/media/${ownerRepo}/refs/heads/${encodedBranch}/${encoded}`,
			`https://media.githubusercontent.com/media/${ownerRepo}/${encodedBranch}/${encoded}`
		];
	}

	resolveLfsUrl(relPath) {
		const urls = this.resolveLfsFallbackUrls(relPath);
		return urls.length > 0 ? urls[0] : null;
	}

	parseLfsPointer(bytes) {
		if (!bytes || bytes.length === 0 || bytes.length > 512) {
			return null;
		}
		const head = new TextDecoder("utf-8", { fatal: false }).decode(bytes);
		if (!head.startsWith("version https://git-lfs.github.com/spec/v1")) {
			return null;
		}
		const sizeMatch = head.match(/\bsize\s+(\d+)/);
		return {
			size: sizeMatch ? Number(sizeMatch[1]) : 0
		};
	}

	restorePreferences() {
		try {
			const raw = localStorage.getItem(MEDIA_PREFS_KEY);
			if (!raw) {
				return;
			}
			const p = JSON.parse(raw);
			if (!p || typeof p !== "object") {
				return;
			}
			if (typeof p.searchQuery === "string" && this.searchInput) {
				this.searchQuery = p.searchQuery;
				this.searchInput.value = p.searchQuery;
			}
			if (typeof p.typeFilter === "string" && this.typeSelect) {
				this.typeFilter = p.typeFilter;
				this.typeSelect.value = p.typeFilter;
			}
			if (typeof p.sortBy === "string" && this.sortSelect) {
				this.sortBy = p.sortBy;
				this.sortSelect.value = p.sortBy;
			}
			if (typeof p.density === "string" && this.densitySelect) {
				this.densitySelect.value = p.density;
				this.gridEl.classList.remove("density-compact", "density-standard", "density-large");
				this.gridEl.classList.add(`density-${p.density}`);
			}
			if (typeof p.allGifsPlaying === "boolean") {
				this.allGifsPlaying = p.allGifsPlaying;
				this.gifToggleAllBtn.textContent = p.allGifsPlaying ? "Pause Auto Play" : "Auto Play";
			}
			if (Number.isFinite(p.pageSize) && this.pageSizeSelect) {
				this.pageSize = p.pageSize;
				this.pageSizeSelect.value = String(p.pageSize);
			}
			if (Number.isFinite(p.currentPage) && p.currentPage >= 1) {
				this.currentPage = p.currentPage;
			}
			if (Number.isFinite(p.scrollTop)) {
				this.savedScrollTop = p.scrollTop;
			}
		} catch {}
	}

	savePreferences() {
		try {
			const payload = {
				searchQuery: this.searchQuery,
				typeFilter: this.typeFilter,
				sortBy: this.sortBy,
				density: this.densitySelect ? this.densitySelect.value : "standard",
				allGifsPlaying: this.allGifsPlaying,
				pageSize: this.pageSize,
				currentPage: this.currentPage,
				scrollTop: this.scrollAreaEl ? this.scrollAreaEl.scrollTop : 0
			};
			localStorage.setItem(MEDIA_PREFS_KEY, JSON.stringify(payload));
		} catch {}
	}

	bindEvents() {
		this.searchInput.addEventListener("input", () => {
			this.searchQuery = this.searchInput.value.trim().toLowerCase();
			this.applyFilters();
			this.savePreferences();
		});
		this.typeSelect.addEventListener("change", () => {
			this.typeFilter = this.typeSelect.value;
			this.applyFilters();
			this.savePreferences();
		});
		this.sortSelect.addEventListener("change", () => {
			this.sortBy = this.sortSelect.value;
			this.applyFilters();
			this.savePreferences();
		});
		this.densitySelect.addEventListener("change", () => {
			this.gridEl.classList.remove("density-compact", "density-standard", "density-large");
			this.gridEl.classList.add(`density-${this.densitySelect.value}`);
			this.savePreferences();
		});
		this.gifToggleAllBtn.addEventListener("click", () => {
			this.allGifsPlaying = !this.allGifsPlaying;
			this.gifToggleAllBtn.textContent = this.allGifsPlaying ? "Pause Auto Play" : "Auto Play";
			for (const card of this.gridEl.querySelectorAll(".media-card")) {
				const refs = card._refs;
				if (!refs) {
					continue;
				}
				const { item, thumbWrap, playBtn } = refs;
				if (item.ext === "gif" && item.loaded) {
					if (item.playingGif !== this.allGifsPlaying) {
						this.toggleGifPlayback(card, item, playBtn);
					}
				} else if (VIDEO_EXTENSIONS.has(item.ext)) {
					const video = thumbWrap.querySelector("video");
					if (video) {
						if (this.allGifsPlaying) {
							video.muted = true;
							video.loop = true;
							video.play().catch(() => {});
						} else {
							video.pause();
						}
					}
				}
			}
			this.savePreferences();
		});
		if (this.pageSizeSelect) {
			this.pageSizeSelect.addEventListener("change", () => {
				this.pageSize = Number(this.pageSizeSelect.value) || 25;
				this.currentPage = 1;
				this.renderGrid();
				if (this.scrollAreaEl) { this.scrollAreaEl.scrollTop = 0; }
				this.savePreferences();
			});
		}
		if (this.scrollAreaEl) {
			let scrollSaveTimer = null;
			this.scrollAreaEl.addEventListener("scroll", () => {
				clearTimeout(scrollSaveTimer);
				scrollSaveTimer = setTimeout(() => this.savePreferences(), 180);
			}, { passive: true });
		}
		if (this.pagePrevBtn) {
			this.pagePrevBtn.addEventListener("click", () => this.goToPage(this.currentPage - 1));
		}
		if (this.pageNextBtn) {
			this.pageNextBtn.addEventListener("click", () => this.goToPage(this.currentPage + 1));
		}
		if (this.pageSelect) {
			this.pageSelect.addEventListener("change", () => this.goToPage(Number(this.pageSelect.value)));
		}

		this.lightboxZoomOut.addEventListener("click", () => this.setLightboxZoom(this.lightboxZoom * 0.8));
		this.lightboxZoomIn.addEventListener("click", () => this.setLightboxZoom(this.lightboxZoom * 1.25));
		this.lightboxZoomReset.addEventListener("click", () => this.setLightboxZoom(1));
		if (this.lightboxFramePrev) {
			this.lightboxFramePrev.addEventListener("click", () => this.stepVideoFrame(-1));
		}
		if (this.lightboxFrameNext) {
			this.lightboxFrameNext.addEventListener("click", () => this.stepVideoFrame(1));
		}
		if (this.lightboxSpeed && this.lightboxVideo) {
			this.lightboxSpeed.addEventListener("change", () => {
				this.lightboxVideo.playbackRate = Number(this.lightboxSpeed.value) || 1;
			});
		}
		if (this.lightboxFullscreen) {
			this.lightboxFullscreen.addEventListener("click", () => this.toggleFullscreen());
		}
		document.addEventListener("fullscreenchange", () => {
			const isNativeFs = document.fullscreenElement === this.lightboxEl;
			this.isFullscreenFallback = isNativeFs;
			this.lightboxEl.classList.toggle("is-fullscreen", isNativeFs);
			if (this.lightboxFullscreen) {
				this.lightboxFullscreen.textContent = isNativeFs ? "Exit Fullscreen" : "Fullscreen";
			}
			this.clampLightboxPan();
			this.applyLightboxTransform();
		});
		if (this.lightboxCopyLink) {
			this.lightboxCopyLink.addEventListener("click", async () => {
				const targetPath = this.standaloneItem
					? this.standaloneItem.path
					: (this.activeIndex >= 0 ? this.filteredItems[this.activeIndex].path : "");
				if (targetPath && navigator.clipboard) {
					const baseUrl = new URL("./", window.location.href).href.split("#")[0].split("?")[0];
					const directUrl = `${baseUrl}#view=media&media=${encodeURIComponent(targetPath)}`;
					try {
						await navigator.clipboard.writeText(directUrl);
						this.lightboxCopyLink.textContent = "Copied";
						if (this.onAnnounce) {
							this.onAnnounce("Direct media link copied to clipboard");
						}
						setTimeout(() => { this.lightboxCopyLink.textContent = "Copy Link"; }, 1200);
					} catch {}
				}
			});
		}
		this.lightboxCopy.addEventListener("click", async () => {
			const targetPath = this.standaloneItem
				? this.standaloneItem.path
				: (this.activeIndex >= 0 ? this.filteredItems[this.activeIndex].path : "");
			if (targetPath && navigator.clipboard) {
				try {
					await navigator.clipboard.writeText(targetPath);
					this.lightboxCopy.textContent = "Copied";
					if (this.onAnnounce) {
						this.onAnnounce("Media path copied to clipboard");
					}
					setTimeout(() => { this.lightboxCopy.textContent = "Copy Path"; }, 1200);
				} catch {}
			}
		});
		this.lightboxClose.addEventListener("click", () => this.closeLightbox());
		this.lightboxPrev.addEventListener("click", () => this.stepLightbox(-1));
		this.lightboxNext.addEventListener("click", () => this.stepLightbox(1));

		if (this.lightboxStage) {
			this.lightboxStage.addEventListener("wheel", (e) => {
				e.preventDefault();
				const factor = e.deltaY < 0 ? 1.15 : 0.87;
				this.zoomAtPoint(this.lightboxZoom * factor, e.clientX, e.clientY);
			}, { passive: false });

			this.lightboxStage.addEventListener("dblclick", (e) => {
				if (this.lightboxImg.hidden) {
					return;
				}
				this.zoomAtPoint(this.lightboxZoom > 1.05 ? 1 : 2.25, e.clientX, e.clientY);
			});

			this.lightboxStage.addEventListener("mousedown", (e) => {
				if (e.button !== 0 || this.lightboxImg.hidden) {
					return;
				}
				e.preventDefault();
				this.lbDragging = true;
				this.lbDragMoved = false;
				this.lbLastX = e.clientX;
				this.lbLastY = e.clientY;
				this.lightboxStage.classList.add("is-dragging");
			});

			window.addEventListener("mousemove", (e) => {
				if (!this.lbDragging) {
					return;
				}
				const dx = e.clientX - this.lbLastX;
				const dy = e.clientY - this.lbLastY;
				if (Math.abs(dx) > 2 || Math.abs(dy) > 2) {
					this.lbDragMoved = true;
				}
				if (this.lightboxZoom > 1) {
					this.lightboxPanX += dx;
					this.lightboxPanY += dy;
					this.clampLightboxPan();
					this.applyLightboxTransform();
				}
				this.lbLastX = e.clientX;
				this.lbLastY = e.clientY;
			});

			window.addEventListener("mouseup", (e) => {
				if (!this.lbDragging) {
					return;
				}
				this.lbDragging = false;
				this.lightboxStage.classList.remove("is-dragging");
				if (!this.lbDragMoved && e.target === this.lightboxStage && this.lightboxZoom <= 1) {
					this.closeLightbox();
				}
			});

			this.lightboxStage.addEventListener("touchstart", (e) => {
				if (this.lightboxImg.hidden) {
					return;
				}
				if (e.touches.length === 1) {
					this.lbDragging = true;
					this.lbDragMoved = false;
					this.lbTouchStartX = e.touches[0].clientX;
					this.lbTouchStartY = e.touches[0].clientY;
					this.lbLastX = e.touches[0].clientX;
					this.lbLastY = e.touches[0].clientY;
				} else if (e.touches.length === 2) {
					this.lbDragging = false;
					this.lbPinchDist = Math.hypot(
						e.touches[0].clientX - e.touches[1].clientX,
						e.touches[0].clientY - e.touches[1].clientY
					);
					this.lbPinchMidX = (e.touches[0].clientX + e.touches[1].clientX) * 0.5;
					this.lbPinchMidY = (e.touches[0].clientY + e.touches[1].clientY) * 0.5;
				}
			}, { passive: true });

			this.lightboxStage.addEventListener("touchmove", (e) => {
				if (this.lightboxImg.hidden) {
					return;
				}
				if (e.touches.length === 1 && this.lbDragging) {
					const dx = e.touches[0].clientX - this.lbLastX;
					const dy = e.touches[0].clientY - this.lbLastY;
					if (Math.abs(dx) > 3 || Math.abs(dy) > 3) {
						this.lbDragMoved = true;
					}
					if (this.lightboxZoom > 1) {
						e.preventDefault();
						this.lightboxPanX += dx;
						this.lightboxPanY += dy;
						this.clampLightboxPan();
						this.applyLightboxTransform();
					}
					this.lbLastX = e.touches[0].clientX;
					this.lbLastY = e.touches[0].clientY;
				} else if (e.touches.length === 2) {
					e.preventDefault();
					const midX = (e.touches[0].clientX + e.touches[1].clientX) * 0.5;
					const midY = (e.touches[0].clientY + e.touches[1].clientY) * 0.5;
					const dist = Math.hypot(
						e.touches[0].clientX - e.touches[1].clientX,
						e.touches[0].clientY - e.touches[1].clientY
					);
					this.lightboxPanX += midX - this.lbPinchMidX;
					this.lightboxPanY += midY - this.lbPinchMidY;
					if (this.lbPinchDist > 0 && dist > 0) {
						this.zoomAtPoint(this.lightboxZoom * (dist / this.lbPinchDist), midX, midY);
					} else {
						this.clampLightboxPan();
						this.applyLightboxTransform();
					}
					this.lbPinchDist = dist;
					this.lbPinchMidX = midX;
					this.lbPinchMidY = midY;
				}
			}, { passive: false });

			this.lightboxStage.addEventListener("touchend", (e) => {
				if (this.lightboxImg.hidden) {
					return;
				}
				if (e.touches.length === 1) {
					this.lbPinchDist = 0;
					this.lbDragging = true;
					this.lbDragMoved = true;
					this.lbLastX = e.touches[0].clientX;
					this.lbLastY = e.touches[0].clientY;
					return;
				}
				if (e.touches.length === 0 && e.changedTouches.length > 0) {
					const touch = e.changedTouches[0];
					if (!this.lbDragMoved) {
						const now = Date.now();
						if (now - this.lbLastTapTime < 280) {
							this.lbLastTapTime = 0;
							this.zoomAtPoint(this.lightboxZoom > 1.05 ? 1 : 2.25, touch.clientX, touch.clientY);
						} else {
							this.lbLastTapTime = now;
						}
					} else if (this.lbDragging && this.lightboxZoom <= 1) {
						const dx = touch.clientX - this.lbTouchStartX;
						const dy = touch.clientY - this.lbTouchStartY;
						if (Math.abs(dx) > 52 && Math.abs(dx) > Math.abs(dy) * 1.3) {
							this.stepLightbox(dx < 0 ? 1 : -1);
						} else if (dy > 80 && dy > Math.abs(dx) * 1.4) {
							this.closeLightbox();
						}
					}
				}
				this.lbDragging = false;
				this.lbPinchDist = 0;
			}, { passive: true });

			this.lightboxStage.addEventListener("touchcancel", () => {
				this.lbDragging = false;
				this.lbPinchDist = 0;
			}, { passive: true });
		}

		window.addEventListener("keydown", (e) => {
			if (this.lightboxEl.hidden) {
				return;
			}
			if (e.key === "Escape") {
				e.preventDefault();
				e.stopPropagation();
				this.closeLightbox();
			} else if (e.key === "Tab") {
				const focusables = Array.from(this.lightboxEl.querySelectorAll('button:not([disabled]):not([hidden]), a[href]:not([hidden]), select:not([disabled]):not([hidden]), [tabindex]:not([tabindex="-1"])'))
					.filter((el) => el.offsetParent !== null);
				if (focusables.length > 0) {
					const first = focusables[0];
					const last = focusables[focusables.length - 1];
					if (e.shiftKey && (document.activeElement === first || !this.lightboxEl.contains(document.activeElement))) {
						e.preventDefault();
						last.focus();
					} else if (!e.shiftKey && document.activeElement === last) {
						e.preventDefault();
						first.focus();
					}
				}
			} else if (e.key === "ArrowLeft") {
				this.stepLightbox(-1);
			} else if (e.key === "ArrowRight") {
				this.stepLightbox(1);
			} else if (e.key === "+" || e.key === "=") {
				this.setLightboxZoom(this.lightboxZoom * 1.25);
			} else if (e.key === "-") {
				this.setLightboxZoom(this.lightboxZoom * 0.8);
			} else if (e.key === "0") {
				this.setLightboxZoom(1);
			} else if (e.key === "f" || e.key === "F") {
				this.toggleFullscreen();
			}
		});
	}

	async discoverMedia(docsList) {
		const map = new Map();
		const addCandidate = (rawPath, alt = "", sizeBytes = 0, sourceDoc = "") => {
			const norm = normalizePath(rawPath);
			if (!norm.startsWith("assets/media/")) {
				return;
			}
			const ext = getExtension(norm);
			if (!MEDIA_EXTENSIONS.has(ext)) {
				return;
			}
			if (!map.has(norm)) {
				map.set(norm, {
					path: norm,
					name: norm.split("/").pop(),
					ext: ext === "jpeg" ? "jpg" : ext,
					alt,
					sourceDocs: sourceDoc ? [sourceDoc] : [],
					sizeBytes,
					width: 0,
					height: 0,
					mimeType: "",
					meta: {},
					loaded: false,
					loading: false,
					playingGif: false
				});
			} else {
				const existing = map.get(norm);
				if (sizeBytes > 0 && existing.sizeBytes === 0) {
					existing.sizeBytes = sizeBytes;
				}
				if (alt && !existing.alt) {
					existing.alt = alt;
				}
				if (sourceDoc && !existing.sourceDocs.includes(sourceDoc)) {
					existing.sourceDocs.push(sourceDoc);
				}
			}
		};

		try {
			const siteRootUrl = new URL("./", window.location.href);
			const dirQueue = [new URL("assets/media/", siteRootUrl)];
			const visitedDirs = new Set();
			while (dirQueue.length > 0 && visitedDirs.size < 32) {
				const dirUrl = dirQueue.shift();
				if (visitedDirs.has(dirUrl.href)) {
					continue;
				}
				visitedDirs.add(dirUrl.href);
				const dirCtrl = typeof AbortController !== "undefined" ? new AbortController() : null;
				const dirTimer = dirCtrl ? setTimeout(() => dirCtrl.abort(), 8000) : null;
				let dirRes = null;
				try {
					dirRes = await fetch(dirUrl.href, {
						cache: "no-cache",
						signal: dirCtrl ? dirCtrl.signal : undefined
					});
				} finally {
					if (dirTimer !== null) { clearTimeout(dirTimer); }
				}
				if (!dirRes.ok) {
					continue;
				}
				const contentType = (dirRes.headers.get("content-type") || "").toLowerCase();
				if (!contentType.includes("text/html")) {
					continue;
				}
				const html = await dirRes.text();
				const doc = new DOMParser().parseFromString(html, "text/html");
				const anchors = doc.querySelectorAll("a[href]");
				for (const a of anchors) {
					const rawHref = a.getAttribute("href");
					if (!rawHref || rawHref.startsWith("?") || rawHref.startsWith("#")) {
						continue;
					}
					let resolved = null;
					try {
						resolved = new URL(rawHref, dirUrl);
					} catch {
						continue;
					}
					if (resolved.origin !== window.location.origin) {
						continue;
					}
					if (!resolved.pathname.startsWith(dirUrl.pathname) || resolved.pathname === dirUrl.pathname) {
						continue;
					}
					const relPath = decodeURIComponent(resolved.pathname.slice(siteRootUrl.pathname.length));
					if (relPath.endsWith("/")) {
						dirQueue.push(resolved);
					} else {
						addCandidate(relPath);
					}
				}
			}
		} catch {}

		await Promise.allSettled((docsList || []).map(async (doc) => {
			try {
				const content = await fetchTextFile(doc.path);
				const refs = extractMediaPathsFromMarkdown(content);
				for (const r of refs) {
					addCandidate(r.path, r.alt, 0, doc.path);
				}
			} catch {}
		}));

		const remoteRepo = await this.ensureRepoInfo();

		if (remoteRepo) {
			const apiCtrl = typeof AbortController !== "undefined" ? new AbortController() : null;
			const apiTimer = apiCtrl ? setTimeout(() => apiCtrl.abort(), 10000) : null;
			try {
				const apiRes = await fetch(`https://api.github.com/repos/${remoteRepo}/contents/assets/media`, {
					signal: apiCtrl ? apiCtrl.signal : undefined
				});
				if (apiRes.ok) {
					const entries = await apiRes.json();
					if (Array.isArray(entries)) {
						for (const item of entries) {
							if (item.type === "file") {
								addCandidate(item.path, "", Number(item.size || 0));
							}
						}
					}
				}
			} catch {} finally {
				if (apiTimer !== null) { clearTimeout(apiTimer); }
			}
		}

		return Array.from(map.values()).sort((a, b) => a.name.localeCompare(b.name));
	}

	async load(docsList) {
		if (this.loaded) {
			return;
		}
		this.statusBanner.hidden = true;
		if (this.loadingEl) {
			this.loadingEl.hidden = false;
		}
		this.items = await this.discoverMedia(docsList);
		this.loaded = true;
		if (this.loadingEl) {
			this.loadingEl.hidden = true;
		}
		if (this.items.length === 0) {
			this.statusBanner.hidden = false;
			this.statusBanner.textContent = "No media files found in assets/media.";
		}
		const targetPage = this.currentPage;
		const targetScroll = this.savedScrollTop;
		this.applyFilters(targetPage);
		if (this.scrollAreaEl && targetScroll > 0) {
			requestAnimationFrame(() => {
				this.scrollAreaEl.scrollTop = targetScroll;
			});
		}
	}

	applyFilters(preservedPage = 1) {
		this.filteredItems = this.items.filter((item) => {
			if (this.typeFilter && item.ext !== this.typeFilter) {
				return false;
			}
			if (this.searchQuery && !item.path.toLowerCase().includes(this.searchQuery) && !item.alt.toLowerCase().includes(this.searchQuery)) {
				return false;
			}
			return true;
		});
		this.filteredItems.sort((a, b) => {
			if (this.sortBy === "name-desc") { return b.name.localeCompare(a.name); }
			if (this.sortBy === "size-desc") { return (b.sizeBytes || 0) - (a.sizeBytes || 0) || a.name.localeCompare(b.name); }
			if (this.sortBy === "res-desc") { return ((b.width * b.height) || 0) - ((a.width * a.height) || 0) || a.name.localeCompare(b.name); }
			if (this.sortBy === "ext-asc") { return a.ext.localeCompare(b.ext) || a.name.localeCompare(b.name); }
			return a.name.localeCompare(b.name);
		});
		const totalPages = Math.max(1, Math.ceil(this.filteredItems.length / this.pageSize));
		this.currentPage = Math.min(totalPages, Math.max(1, preservedPage));
		const totalSize = this.filteredItems.reduce((acc, it) => acc + (it.sizeBytes || 0), 0);
		this.statsEl.textContent = `${this.filteredItems.length} / ${this.items.length} files${totalSize > 0 ? ` (${formatBytes(totalSize)})` : ""}`;
		if (this.onAnnounce) {
			this.onAnnounce(`${this.filteredItems.length} media files shown`);
		}
		this.renderGrid();
	}

	resetToInitialView() {
		if (!this.lightboxEl.hidden) {
			this.closeLightbox();
		}
		this.currentPage = 1;
		if (this.loaded) {
			this.renderGrid();
		}
		if (this.scrollAreaEl) {
			this.scrollAreaEl.scrollTop = 0;
		}
		this.savePreferences();
	}

	openMediaByPath(mediaPath) {
		const clean = normalizePath(mediaPath);
		if (!clean) {
			return;
		}
		const idx = this.filteredItems.findIndex((it) => it.path === clean);
		if (idx >= 0) {
			this.openLightbox(idx);
			return;
		}
		const rawIdx = this.items.findIndex((it) => it.path === clean);
		if (rawIdx >= 0) {
			this.searchQuery = "";
			this.typeFilter = "";
			if (this.searchInput) { this.searchInput.value = ""; }
			if (this.typeSelect) { this.typeSelect.value = ""; }
			this.applyFilters(1);
			const nextIdx = this.filteredItems.findIndex((it) => it.path === clean);
			if (nextIdx >= 0) {
				this.openLightbox(nextIdx);
				return;
			}
		}
		this.openSingleImage(clean, "");
	}

	goToPage(pageNum) {
		const totalPages = Math.max(1, Math.ceil(this.filteredItems.length / this.pageSize));
		const next = Math.min(totalPages, Math.max(1, Number(pageNum) || 1));
		if (next === this.currentPage) {
			return;
		}
		this.currentPage = next;
		this.renderGrid();
		if (this.scrollAreaEl) {
			this.scrollAreaEl.scrollTop = 0;
		}
		this.savePreferences();
	}

	updatePaginationControls() {
		if (!this.paginationEl) {
			return;
		}
		const total = this.filteredItems.length;
		if (total === 0) {
			this.paginationEl.hidden = true;
			return;
		}
		this.paginationEl.hidden = false;
		const totalPages = Math.max(1, Math.ceil(total / this.pageSize));
		if (this.currentPage > totalPages) {
			this.currentPage = totalPages;
		}
		const multiPage = totalPages > 1;
		if (this.pageNavGroupEl) {
			this.pageNavGroupEl.hidden = !multiPage;
		}
		if (this.pagePrevBtn) {
			this.pagePrevBtn.hidden = !multiPage || this.currentPage <= 1;
			this.pagePrevBtn.disabled = this.currentPage <= 1;
		}
		if (this.pageNextBtn) {
			this.pageNextBtn.hidden = !multiPage || this.currentPage >= totalPages;
			this.pageNextBtn.disabled = this.currentPage >= totalPages;
		}
		if (this.pageLabelEl) {
			this.pageLabelEl.hidden = !multiPage;
		}
		if (this.pageSelect) {
			this.pageSelect.hidden = !multiPage;
			if (multiPage) {
				const frag = document.createDocumentFragment();
				for (let p = 1; p <= totalPages; p += 1) {
					const opt = document.createElement("option");
					opt.value = String(p);
					opt.textContent = String(p);
					if (p === this.currentPage) {
						opt.selected = true;
					}
					frag.appendChild(opt);
				}
				this.pageSelect.replaceChildren(frag);
			}
		}
		if (this.pageTotalEl) {
			this.pageTotalEl.hidden = !multiPage;
			this.pageTotalEl.textContent = `/ ${totalPages}`;
		}
	}

	renderGrid() {
		if (this.observer) {
			this.observer.disconnect();
		}
		this.loadQueue = [];
		this.updatePaginationControls();
		const frag = document.createDocumentFragment();

		this.observer = new IntersectionObserver((entries) => {
			for (const entry of entries) {
				if (entry.isIntersecting) {
					const card = entry.target;
					this.observer.unobserve(card);
					this.enqueueCardLoad(card);
				}
			}
		}, { root: this.gridEl.parentElement, rootMargin: "240px" });

		const startIndex = (this.currentPage - 1) * this.pageSize;
		const endIndex = Math.min(this.filteredItems.length, startIndex + this.pageSize);
		for (let index = startIndex; index < endIndex; index += 1) {
			const item = this.filteredItems[index];
			const card = document.createElement("article");
			card.className = "media-card";
			card.dataset.index = String(index);

			const thumbWrap = document.createElement("div");
			thumbWrap.className = "media-thumb-wrap";
			if (item.avgColor) {
				thumbWrap.style.backgroundColor = item.avgColor;
			}
			const statusSpan = document.createElement("span");
			statusSpan.className = "media-thumb-status";
			statusSpan.textContent = "Queued...";
			thumbWrap.appendChild(statusSpan);
			thumbWrap.addEventListener("click", () => this.openLightbox(index));

			const body = document.createElement("div");
			body.className = "media-card-body";

			const title = document.createElement("div");
			title.className = "media-card-title";
			title.textContent = item.name;
			title.title = item.path;

			const meta = document.createElement("div");
			meta.className = "media-card-meta";
			meta.innerHTML = `<span>${escapeHtml(item.ext.toUpperCase())}</span><span>${formatBytes(item.sizeBytes)}</span>`;

			const details = document.createElement("div");
			details.className = "media-card-details";
			const detailSummary = formatMetaSummary(item);
			if (detailSummary) {
				details.textContent = detailSummary;
			} else if (item.alt) {
				details.textContent = item.alt;
			} else {
				details.hidden = true;
			}

			const actions = document.createElement("div");
			actions.className = "media-card-actions";

			const openBtn = document.createElement("button");
			openBtn.type = "button";
			openBtn.className = "btn-secondary btn-sm";
			openBtn.textContent = "Inspect";
			openBtn.addEventListener("click", () => this.openLightbox(index));
			actions.appendChild(openBtn);

			let playBtn = null;
			if (item.ext === "gif") {
				item.playingGif = this.allGifsPlaying;
				playBtn = document.createElement("button");
				playBtn.type = "button";
				playBtn.className = "btn-secondary btn-sm";
				playBtn.textContent = item.playingGif ? "Pause" : "Play";
				playBtn.addEventListener("click", () => this.toggleGifPlayback(card, item, playBtn));
				actions.appendChild(playBtn);
			}

			body.appendChild(title);
			body.appendChild(meta);
			body.appendChild(details);
			body.appendChild(actions);
			card.appendChild(thumbWrap);
			card.appendChild(body);
			frag.appendChild(card);

			card._refs = { item, thumbWrap, statusSpan, meta, details, playBtn };
			this.observer.observe(card);
		}
		this.gridEl.replaceChildren(frag);
	}

	enqueueCardLoad(card) {
		this.loadQueue.push(card);
		this.pumpLoadQueue();
	}

	pumpLoadQueue() {
		while (this.activeLoads < this.maxConcurrentLoads && this.loadQueue.length > 0) {
			const card = this.loadQueue.shift();
			this.activeLoads += 1;
			this.loadCardThumbnail(card).finally(() => {
				this.activeLoads -= 1;
				this.pumpLoadQueue();
			});
		}
	}

	async fetchWithRetry(url, timeoutMs = 25000, maxRetries = 2) {
		let lastError = null;
		for (let attempt = 0; attempt <= maxRetries; attempt += 1) {
			if (attempt > 0) {
				await new Promise((resolve) => setTimeout(resolve, 500 * attempt));
			}
			const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
			const timer = ctrl ? setTimeout(() => ctrl.abort(), timeoutMs) : null;
			try {
				const response = await fetch(url, {
					cache: attempt > 0 ? "no-store" : "default",
					signal: ctrl ? ctrl.signal : undefined
				});
				if (response.ok) {
					return response;
				}
				if (response.status >= 400 && response.status < 500 && response.status !== 408 && response.status !== 429) {
					return response;
				}
				lastError = new Error(`HTTP ${response.status}`);
			} catch (err) {
				lastError = err;
			} finally {
				if (timer !== null) {
					clearTimeout(timer);
				}
			}
		}
		throw lastError || new Error("Network error");
	}

	async decodeBlobToThumbnailCanvas(blob, item) {
		try {
			const bitmap = await createImageBitmap(blob);
			item.width = bitmap.width;
			item.height = bitmap.height;
			const maxW = 560;
			const scale = Math.min(1, maxW / Math.max(1, bitmap.width));
			const targetW = Math.max(1, Math.round(bitmap.width * scale));
			const targetH = Math.max(1, Math.round(bitmap.height * scale));
			const canvas = document.createElement("canvas");
			canvas.className = "media-thumb-canvas";
			canvas.width = targetW;
			canvas.height = targetH;
			const ctx = canvas.getContext("2d");
			ctx.drawImage(bitmap, 0, 0, targetW, targetH);
			item.avgColor = computeAverageColor(bitmap);
			bitmap.close();
			return canvas;
		} catch {
			const objUrl = URL.createObjectURL(blob);
			try {
				const img = await new Promise((resolve, reject) => {
					const el = new Image();
					el.decoding = "async";
					el.onload = () => resolve(el);
					el.onerror = () => reject(new Error("Image decode failed"));
					el.src = objUrl;
				});
				item.width = img.naturalWidth || 0;
				item.height = img.naturalHeight || 0;
				const maxW = 560;
				const scale = Math.min(1, maxW / Math.max(1, item.width));
				const targetW = Math.max(1, Math.round(item.width * scale));
				const targetH = Math.max(1, Math.round(item.height * scale));
				const canvas = document.createElement("canvas");
				canvas.className = "media-thumb-canvas";
				canvas.width = targetW;
				canvas.height = targetH;
				const ctx = canvas.getContext("2d");
				ctx.drawImage(img, 0, 0, targetW, targetH);
				item.avgColor = computeAverageColor(img);
				return canvas;
			} finally {
				URL.revokeObjectURL(objUrl);
			}
		}
	}

	async loadCardThumbnail(card) {
		const { item, thumbWrap, statusSpan, meta, details } = card._refs;
		if (item.loading) {
			return;
		}
		item.loading = true;
		statusSpan.textContent = "Loading...";

		if (VIDEO_EXTENSIONS.has(item.ext)) {
			try {
				const video = document.createElement("video");
				video.className = "media-thumb-img";
				video.controls = true;
				video.loop = true;
				video.muted = this.allGifsPlaying;
				video.autoplay = this.allGifsPlaying;
				video.playsInline = true;
				video.preload = "metadata";
				video.src = item.resolvedUrl || item.path;
				video.addEventListener("error", async () => {
					await this.ensureRepoInfo();
					const urls = this.resolveLfsFallbackUrls(item.path);
					const idx = Number(video.dataset.lfsRetryIndex || 0);
					if (idx >= urls.length) {
						return;
					}
					video.dataset.lfsRetryIndex = String(idx + 1);
					const lfsUrl = urls[idx];
					if (lfsUrl && video.src !== lfsUrl) {
						item.resolvedUrl = lfsUrl;
						video.src = lfsUrl;
					}
				});
				video.addEventListener("loadeddata", () => {
					item.avgColor = computeAverageColor(video);
					thumbWrap.style.backgroundColor = item.avgColor;
				}, { once: true });
				video.addEventListener("loadedmetadata", () => {
					item.width = video.videoWidth || 0;
					item.height = video.videoHeight || 0;
					item.meta = { durationSec: Number.isFinite(video.duration) ? video.duration : 0 };
					meta.innerHTML = `<span>${item.ext.toUpperCase()}${item.width ? ` | ${item.width}x${item.height}` : ""}</span><span>${item.meta.durationSec ? `${item.meta.durationSec.toFixed(1)}s` : formatBytes(item.sizeBytes)}</span>`;
					const parts = [];
					if (item.width && item.height) { parts.push(`${item.width}x${item.height}`); }
					if (item.meta.durationSec) { parts.push(`${item.meta.durationSec.toFixed(2)}s`); }
					if (parts.length > 0) {
						details.hidden = false;
						details.textContent = parts.join(" | ");
					}
				}, { once: true });
				thumbWrap.innerHTML = "";
				thumbWrap.appendChild(video);
				meta.innerHTML = `<span>${item.ext.toUpperCase()}</span><span>${formatBytes(item.sizeBytes)}</span>`;
				item.loaded = true;
			} catch (err) {
				statusSpan.textContent = `Error: ${err.message}`;
			} finally {
				item.loading = false;
			}
			return;
		}

		try {
			const response = await this.fetchWithRetry(item.resolvedUrl || item.path, 25000, 2);
			if (!response.ok) {
				throw new Error(`HTTP ${response.status}`);
			}
			const contentLength = Number(response.headers.get("content-length") || 0);
			if (contentLength > 0) {
				item.sizeBytes = contentLength;
			}
			item.mimeType = response.headers.get("content-type") || "";
			let buffer = await response.arrayBuffer();
			if (buffer.byteLength > 0) {
				item.sizeBytes = buffer.byteLength;
			}
			let bytes = new Uint8Array(buffer);
			const lfsInfo = this.parseLfsPointer(bytes);
			if (lfsInfo) {
				if (lfsInfo.size > 0) {
					item.sizeBytes = lfsInfo.size;
				}
				await this.ensureRepoInfo();
				const candidateUrls = this.resolveLfsFallbackUrls(item.path);
				let fetched = false;
				let lastStatus = 0;
				for (const lfsUrl of candidateUrls) {
					let lfsRes = null;
					try {
						lfsRes = await this.fetchWithRetry(lfsUrl, 25000, 2);
					} catch {
						continue;
					}
					lastStatus = lfsRes.status;
					if (!lfsRes.ok) {
						continue;
					}
					const nextBuf = await lfsRes.arrayBuffer();
					const nextBytes = new Uint8Array(nextBuf);
					if (this.parseLfsPointer(nextBytes)) {
						continue;
					}
					item.resolvedUrl = lfsUrl;
					item.mimeType = lfsRes.headers.get("content-type") || item.mimeType;
					buffer = nextBuf;
					if (buffer.byteLength > 0) {
						item.sizeBytes = buffer.byteLength;
					}
					bytes = nextBytes;
					fetched = true;
					break;
				}
				if (!fetched) {
					throw new Error(lastStatus ? `LFS HTTP ${lastStatus}` : "Git LFS pointer detected");
				}
			}
			item.meta = parseBinaryMediaMetadata(item.ext, bytes);
			const blob = new Blob([buffer], { type: item.mimeType || undefined });

			if (item.ext === "svg") {
				const svgText = new TextDecoder("utf-8").decode(bytes);
				const doc = new DOMParser().parseFromString(svgText, "image/svg+xml");
				const svgEl = doc.documentElement;
				if (svgEl) {
					const vb = svgEl.getAttribute("viewBox");
					if (vb) {
						item.meta.viewBox = vb;
					}
					item.meta.elements = svgEl.querySelectorAll("*").length;
				}
				const url = URL.createObjectURL(blob);
				const img = document.createElement("img");
				img.className = "media-thumb-img";
				img.decoding = "async";
				img.alt = item.alt || item.name;
				img.addEventListener("load", () => {
					item.avgColor = computeAverageColor(img);
					thumbWrap.style.backgroundColor = item.avgColor;
					URL.revokeObjectURL(url);
				}, { once: true });
				img.addEventListener("error", () => URL.revokeObjectURL(url), { once: true });
				img.src = url;
				thumbWrap.innerHTML = "";
				thumbWrap.appendChild(img);
				meta.innerHTML = `<span>SVG</span><span>${formatBytes(item.sizeBytes)}</span>`;
				if (item.meta.viewBox || item.meta.elements) {
					details.hidden = false;
					details.textContent = [item.meta.viewBox ? `viewBox ${item.meta.viewBox}` : "", item.meta.elements ? `${item.meta.elements} elements` : ""].filter(Boolean).join(" | ");
				}
				item.loaded = true;
				return;
			}

			const canvas = await this.decodeBlobToThumbnailCanvas(blob, item);
			item.thumbCanvas = canvas;
			thumbWrap.style.backgroundColor = item.avgColor || "#000000";
			thumbWrap.innerHTML = "";
			if (item.ext === "gif" && item.playingGif) {
				const img = document.createElement("img");
				img.className = "media-thumb-img";
				img.decoding = "async";
				img.alt = item.alt || item.name;
				img.src = item.resolvedUrl || item.path;
				thumbWrap.appendChild(img);
			} else {
				thumbWrap.appendChild(canvas);
			}
			meta.innerHTML = `<span>${item.ext.toUpperCase()} | ${item.width}x${item.height}</span><span>${formatBytes(item.sizeBytes)}</span>`;
			const summary = formatMetaSummary(item);
			if (summary || item.alt) {
				details.hidden = false;
				details.textContent = summary || item.alt;
			}
			item.loaded = true;
		} catch (err) {
			thumbWrap.innerHTML = "";
			const errSpan = document.createElement("span");
			errSpan.className = "media-thumb-status";
			errSpan.textContent = `Error: ${err.message} `;
			const retryBtn = document.createElement("button");
			retryBtn.type = "button";
			retryBtn.className = "btn-secondary btn-sm";
			retryBtn.textContent = "Retry";
			retryBtn.addEventListener("click", (e) => {
				e.stopPropagation();
				thumbWrap.replaceChildren(statusSpan);
				this.enqueueCardLoad(card);
			});
			errSpan.appendChild(retryBtn);
			thumbWrap.appendChild(errSpan);
		} finally {
			item.loading = false;
		}
	}

	toggleGifPlayback(card, item, btn) {
		const { thumbWrap } = card._refs;
		if (!item.playingGif) {
			const img = document.createElement("img");
			img.className = "media-thumb-img";
			img.decoding = "async";
			img.alt = item.alt || item.name;
			img.src = item.resolvedUrl || item.path;
			thumbWrap.innerHTML = "";
			thumbWrap.appendChild(img);
			item.playingGif = true;
			if (btn) { btn.textContent = "Pause"; }
		} else {
			item.playingGif = false;
			if (btn) { btn.textContent = "Play"; }
			if (item.thumbCanvas) {
				thumbWrap.innerHTML = "";
				thumbWrap.appendChild(item.thumbCanvas);
			}
		}
	}

	clampLightboxPan() {
		if (!this.lightboxStage || !this.lightboxImg || this.lightboxZoom <= 1) {
			this.lightboxPanX = 0;
			this.lightboxPanY = 0;
			return;
		}
		const stageW = this.lightboxStage.clientWidth;
		const stageH = this.lightboxStage.clientHeight;
		const baseW = this.lightboxImg.offsetWidth || stageW;
		const baseH = this.lightboxImg.offsetHeight || stageH;
		const maxX = Math.max(0, (baseW * this.lightboxZoom - stageW) * 0.5);
		const maxY = Math.max(0, (baseH * this.lightboxZoom - stageH) * 0.5);
		this.lightboxPanX = Math.min(maxX, Math.max(-maxX, this.lightboxPanX));
		this.lightboxPanY = Math.min(maxY, Math.max(-maxY, this.lightboxPanY));
	}

	applyLightboxTransform() {
		if (this.lightboxZoom <= 1.001 && Math.abs(this.lightboxZoom - 1) < 0.02) {
			this.lightboxImg.style.transform = "";
		} else {
			this.lightboxImg.style.transform = `translate3d(${this.lightboxPanX}px, ${this.lightboxPanY}px, 0) scale(${this.lightboxZoom})`;
		}
		if (this.lightboxStage) {
			this.lightboxStage.classList.toggle("is-zoomed", this.lightboxZoom > 1);
		}
	}

	zoomAtPoint(targetZoom, clientX, clientY) {
		const prevZoom = this.lightboxZoom;
		const nextZoom = Math.min(6, Math.max(0.5, targetZoom));
		const snapped = Math.abs(nextZoom - 1) < 0.04 ? 1 : nextZoom;
		if (snapped > 1 && this.lightboxStage && Number.isFinite(clientX) && Number.isFinite(clientY)) {
			const rect = this.lightboxStage.getBoundingClientRect();
			const cx = clientX - (rect.left + rect.width * 0.5);
			const cy = clientY - (rect.top + rect.height * 0.5);
			const ratio = snapped / prevZoom;
			this.lightboxPanX = cx - (cx - this.lightboxPanX) * ratio;
			this.lightboxPanY = cy - (cy - this.lightboxPanY) * ratio;
		}
		this.lightboxZoom = snapped;
		this.clampLightboxPan();
		this.lightboxZoomReset.textContent = this.lightboxZoom === 1 ? "Fit" : `${Math.round(this.lightboxZoom * 100)}%`;
		this.applyLightboxTransform();
	}

	setLightboxZoom(zoom) {
		const nextZoom = Math.min(6, Math.max(0.5, zoom));
		this.lightboxZoom = Math.abs(nextZoom - 1) < 0.04 ? 1 : nextZoom;
		this.clampLightboxPan();
		this.lightboxZoomReset.textContent = this.lightboxZoom === 1 ? "Fit" : `${Math.round(this.lightboxZoom * 100)}%`;
		this.applyLightboxTransform();
	}

	toggleFullscreen() {
		if (!this.lightboxEl) {
			return;
		}
		if (document.fullscreenElement === this.lightboxEl) {
			if (document.exitFullscreen) {
				document.exitFullscreen().catch(() => {});
			}
			return;
		}
		if (this.isFullscreenFallback) {
			this.isFullscreenFallback = false;
			this.lightboxEl.classList.remove("is-fullscreen");
			if (this.lightboxFullscreen) { this.lightboxFullscreen.textContent = "Fullscreen"; }
			this.clampLightboxPan();
			this.applyLightboxTransform();
			return;
		}
		this.isFullscreenFallback = true;
		this.lightboxEl.classList.add("is-fullscreen");
		if (this.lightboxFullscreen) { this.lightboxFullscreen.textContent = "Exit Fullscreen"; }
		this.clampLightboxPan();
		this.applyLightboxTransform();
		if (this.lightboxEl.requestFullscreen) {
			this.lightboxEl.requestFullscreen().catch(() => {});
		}
	}

	stepVideoFrame(delta) {
		if (!this.lightboxVideo || this.lightboxVideo.hidden) {
			return;
		}
		if (!this.lightboxVideo.paused) {
			this.lightboxVideo.pause();
		}
		const frameStep = 1 / 30;
		const duration = Number.isFinite(this.lightboxVideo.duration) ? this.lightboxVideo.duration : Infinity;
		this.lightboxVideo.currentTime = Math.min(duration, Math.max(0, this.lightboxVideo.currentTime + delta * frameStep));
	}

	openSingleImage(srcPath, altText = "") {
		if (!srcPath) {
			return;
		}
		if (this.lightboxEl.hidden) {
			this.previousFocusEl = document.activeElement;
		}
		this.activeIndex = -1;
		const cleanName = srcPath.split("/").pop().split("?")[0] || srcPath;
		this.standaloneItem = { path: srcPath, name: cleanName, alt: altText || "" };
		this.lastMediaPath = normalizePath(srcPath);
		this.lightboxPrev.hidden = true;
		this.lightboxNext.hidden = true;
		this.lightboxTitle.textContent = srcPath;
		if (this.lightboxVideo) {
			this.lightboxVideo.pause();
			this.lightboxVideo.removeAttribute("src");
			this.lightboxVideo.hidden = true;
		}
		if (this.lightboxVideoControls) { this.lightboxVideoControls.hidden = true; }
		if (this.lightboxImageControls) { this.lightboxImageControls.hidden = false; }
		this.lightboxImg.hidden = false;
		this.lightboxImg.alt = altText || cleanName;
		this.lightboxImg.dataset.lfsRetryIndex = "0";
		this.lightboxImg.dataset.netRetryCount = "0";
		this.lightboxImg.onerror = async () => {
			await this.ensureRepoInfo();
			const urls = this.resolveLfsFallbackUrls(srcPath);
			const idx = Number(this.lightboxImg.dataset.lfsRetryIndex || 0);
			if (idx < urls.length) {
				this.lightboxImg.dataset.lfsRetryIndex = String(idx + 1);
				const lfsUrl = urls[idx];
				if (lfsUrl && this.lightboxImg.src !== lfsUrl) {
					this.lightboxImg.src = lfsUrl;
					this.lightboxDownload.href = lfsUrl;
					return;
				}
			}
			const netRetries = Number(this.lightboxImg.dataset.netRetryCount || 0);
			if (netRetries < 2) {
				this.lightboxImg.dataset.netRetryCount = String(netRetries + 1);
				const base = urls[0] || srcPath;
				const sep = base.includes("?") ? "&" : "?";
				setTimeout(() => {
					this.lightboxImg.src = `${base}${sep}_r=${netRetries + 1}`;
				}, 600 * (netRetries + 1));
			}
		};
		this.lightboxImg.src = srcPath;
		this.lightboxDownload.href = srcPath;
		this.lightboxDownload.download = cleanName;
		this.setLightboxZoom(1);

		const updateMeta = () => {
			const parts = [`Path: ${srcPath}`];
			if (this.lightboxImg.naturalWidth && this.lightboxImg.naturalHeight) {
				parts.push(`Dimensions: ${this.lightboxImg.naturalWidth}x${this.lightboxImg.naturalHeight}`);
			}
			if (altText) {
				parts.push(`Alt: ${altText}`);
			}
			this.lightboxMeta.textContent = parts.join(" | ");
		};
		if (this.lightboxImg.complete && this.lightboxImg.naturalWidth) {
			updateMeta();
		} else {
			updateMeta();
			this.lightboxImg.addEventListener("load", updateMeta, { once: true });
		}
		this.lightboxEl.hidden = false;
		this.lightboxClose.focus();
	}

	openLightbox(index) {
		if (index < 0 || index >= this.filteredItems.length) {
			return;
		}
		if (this.lightboxEl.hidden) {
			this.previousFocusEl = document.activeElement;
		}
		this.standaloneItem = null;
		this.lightboxPrev.hidden = false;
		this.lightboxNext.hidden = false;
		this.activeIndex = index;
		const item = this.filteredItems[index];
		this.lastMediaPath = item.path;
		const isVideo = VIDEO_EXTENSIONS.has(item.ext);
		const mediaSrc = item.resolvedUrl || item.path;
		this.lightboxTitle.textContent = item.path;
		this.lightboxDownload.href = mediaSrc;
		this.lightboxDownload.download = item.name;
		if (isVideo && this.lightboxVideo) {
			this.lightboxImg.hidden = true;
			this.lightboxImg.removeAttribute("src");
			if (this.lightboxImageControls) { this.lightboxImageControls.hidden = true; }
			if (this.lightboxVideoControls) { this.lightboxVideoControls.hidden = false; }
			this.lightboxVideo.hidden = false;
			this.lightboxVideo.loop = true;
			this.lightboxVideo.dataset.lfsRetryIndex = "0";
			this.lightboxVideo.onerror = async () => {
				await this.ensureRepoInfo();
				const urls = this.resolveLfsFallbackUrls(item.path);
				const idx = Number(this.lightboxVideo.dataset.lfsRetryIndex || 0);
				if (idx >= urls.length) {
					return;
				}
				this.lightboxVideo.dataset.lfsRetryIndex = String(idx + 1);
				const lfsUrl = urls[idx];
				if (lfsUrl && this.lightboxVideo.src !== lfsUrl) {
					item.resolvedUrl = lfsUrl;
					this.lightboxVideo.src = lfsUrl;
					this.lightboxDownload.href = lfsUrl;
				}
			};
			this.lightboxVideo.src = mediaSrc;
			this.lightboxVideo.playbackRate = this.lightboxSpeed ? (Number(this.lightboxSpeed.value) || 1) : 1;
		} else {
			if (this.lightboxVideo) {
				this.lightboxVideo.pause();
				this.lightboxVideo.removeAttribute("src");
				this.lightboxVideo.hidden = true;
			}
			if (this.lightboxVideoControls) { this.lightboxVideoControls.hidden = true; }
			if (this.lightboxImageControls) { this.lightboxImageControls.hidden = false; }
			this.lightboxImg.hidden = false;
			this.lightboxImg.alt = item.alt || item.name;
			this.lightboxImg.dataset.lfsRetryIndex = "0";
			this.lightboxImg.dataset.netRetryCount = "0";
			this.lightboxImg.onerror = async () => {
				await this.ensureRepoInfo();
				const urls = this.resolveLfsFallbackUrls(item.path);
				const idx = Number(this.lightboxImg.dataset.lfsRetryIndex || 0);
				if (idx < urls.length) {
					this.lightboxImg.dataset.lfsRetryIndex = String(idx + 1);
					const lfsUrl = urls[idx];
					if (lfsUrl && this.lightboxImg.src !== lfsUrl) {
						item.resolvedUrl = lfsUrl;
						this.lightboxImg.src = lfsUrl;
						this.lightboxDownload.href = lfsUrl;
						return;
					}
				}
				const netRetries = Number(this.lightboxImg.dataset.netRetryCount || 0);
				if (netRetries < 2) {
					this.lightboxImg.dataset.netRetryCount = String(netRetries + 1);
					const base = urls[0] || mediaSrc;
					const sep = base.includes("?") ? "&" : "?";
					setTimeout(() => {
						this.lightboxImg.src = `${base}${sep}_r=${netRetries + 1}`;
					}, 600 * (netRetries + 1));
				}
			};
			this.lightboxImg.src = mediaSrc;
			this.setLightboxZoom(1);
		}

		const parts = [
			`Format: ${item.ext.toUpperCase()}`,
			item.width && item.height ? `Dimensions: ${item.width}x${item.height} (${formatAspect(item.width, item.height)}, ${((item.width * item.height) / 1000000).toFixed(2)} MP)` : "",
			`Size: ${formatBytes(item.sizeBytes)} (${item.sizeBytes || 0} B)`,
			item.mimeType ? `MIME: ${item.mimeType}` : ""
		];
		if (item.meta) {
			if (item.meta.colorType) { parts.push(`Color: ${item.meta.colorType} (${item.meta.bitDepth}-bit${item.meta.interlaced ? ", interlaced" : ""})`); }
			if (item.meta.version) { parts.push(`GIF: ${item.meta.version}`); }
			if (item.meta.frames) { parts.push(`Frames: ${item.meta.frames}`); }
			if (item.meta.durationMs) { parts.push(`Duration: ${(item.meta.durationMs / 1000).toFixed(2)}s`); }
			if (item.meta.paletteColors) { parts.push(`Palette: ${item.meta.paletteColors} colors`); }
			if (item.meta.codec) { parts.push(`Codec: ${item.meta.codec}`); }
			if (item.meta.viewBox) { parts.push(`viewBox: ${item.meta.viewBox}`); }
			if (item.meta.text) {
				for (const [k, v] of Object.entries(item.meta.text)) {
					parts.push(`${k}: ${v}`);
				}
			}
		}
		if (item.sourceDocs && item.sourceDocs.length > 0) {
			parts.push(`Referenced in: ${item.sourceDocs.join(", ")}`);
		}
		if (item.alt) {
			parts.push(`Alt: ${item.alt}`);
		}
		this.lightboxMeta.textContent = parts.filter(Boolean).join(" | ");
		this.lightboxEl.hidden = false;
		this.lightboxClose.focus();
		if (this.onMediaChange) {
			this.onMediaChange(item.path);
		}
		if (this.onAnnounce) {
			this.onAnnounce(`Opened media ${item.name}`);
		}
	}

	stepLightbox(delta) {
		if (this.standaloneItem || this.filteredItems.length === 0) {
			return;
		}
		const next = (this.activeIndex + delta + this.filteredItems.length) % this.filteredItems.length;
		this.openLightbox(next);
	}

	isLightboxOpen() {
		return Boolean(this.lightboxEl && !this.lightboxEl.hidden);
	}

	getActiveMediaPath() {
		return this.lastMediaPath || "";
	}

	suspendLightbox() {
		if (!this.lightboxEl || this.lightboxEl.hidden) {
			return;
		}
		const preserved = this.lastMediaPath;
		this.closeLightbox(false);
		this.lastMediaPath = preserved;
	}

	closeLightbox(notifyRoute = true) {
		this.isFullscreenFallback = false;
		this.lightboxEl.classList.remove("is-fullscreen");
		if (this.lightboxFullscreen) { this.lightboxFullscreen.textContent = "Fullscreen"; }
		if (document.fullscreenElement === this.lightboxEl && document.exitFullscreen) {
			document.exitFullscreen().catch(() => {});
		}
		this.lightboxZoom = 1;
		this.lightboxPanX = 0;
		this.lightboxPanY = 0;
		this.applyLightboxTransform();
		this.lightboxEl.hidden = true;
		this.lightboxImg.removeAttribute("src");
		if (this.lightboxVideo) {
			this.lightboxVideo.pause();
			this.lightboxVideo.removeAttribute("src");
			this.lightboxVideo.hidden = true;
		}
		this.standaloneItem = null;
		this.lightboxPrev.hidden = false;
		this.lightboxNext.hidden = false;
		this.activeIndex = -1;
		this.lastMediaPath = "";
		if (notifyRoute && this.onMediaChange) {
			this.onMediaChange(null);
		}
		if (this.previousFocusEl && typeof this.previousFocusEl.focus === "function") {
			this.previousFocusEl.focus();
			this.previousFocusEl = null;
		}
	}
}
