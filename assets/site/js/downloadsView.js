import { fetchJsonFile } from "./docsLoader.js";
import { escapeHtml, renderMarkdownDocument } from "./markdown.js";
import { iconSvg } from "./icons.js";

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
	if (bytes < 1073741824) {
		return `${(bytes / 1048576).toFixed(2)} MB`;
	}
	return `${(bytes / 1073741824).toFixed(2)} GB`;
}

function formatDate(isoStr) {
	if (!isoStr) {
		return "-";
	}
	const d = new Date(isoStr);
	if (Number.isNaN(d.getTime())) {
		return String(isoStr).slice(0, 10);
	}
	return d.toISOString().slice(0, 16).replace("T", " ") + " UTC";
}

function extractOwnerRepo(remoteUrl) {
	const m = String(remoteUrl || "").match(/github\.com[:/]([^/]+)\/([^/.\s]+)/i);
	if (m) {
		return `${m[1]}/${m[2].replace(/\.git$/i, "")}`;
	}
	if (window.location.hostname.endsWith(".github.io")) {
		const owner = window.location.hostname.split(".")[0];
		const parts = window.location.pathname.split("/").filter(Boolean);
		if (owner && parts.length > 0) {
			return `${owner}/${parts[0]}`;
		}
	}
	return "Wartets/Relativity-Simulator";
}

function detectClientPlatform() {
	const ua = (navigator.userAgent || "").toLowerCase();
	const plat = (navigator.platform || "").toLowerCase();
	if (plat.includes("win") || ua.includes("windows")) {
		return "windows";
	}
	if (plat.includes("mac") || ua.includes("macintosh") || ua.includes("mac os")) {
		return "macos";
	}
	if (plat.includes("linux") || ua.includes("linux") || ua.includes("x11")) {
		return "linux";
	}
	return "all";
}

function parseVersionTuple(tagOrName) {
	const s = String(tagOrName || "").replace(/^unstable-v?/i, "").replace(/^v/i, "");
	const m = s.match(/(\d+(?:\.\d+)*)/);
	if (!m) {
		return [];
	}
	return m[1].split(".").map((n) => Number.parseInt(n, 10) || 0);
}

function compareVersionTuples(a, b) {
	const len = Math.max(a.length, b.length);
	for (let i = 0; i < len; i += 1) {
		const va = a[i] ?? 0;
		const vb = b[i] ?? 0;
		if (va !== vb) {
			return va - vb;
		}
	}
	return 0;
}

function isDevNewerThanStable(devRelease, stableRelease) {
	if (!devRelease) {
		return false;
	}
	if (!stableRelease) {
		return true;
	}
	const devTime = Date.parse(devRelease.published_at || devRelease.created_at || "") || 0;
	const stableTime = Date.parse(stableRelease.published_at || stableRelease.created_at || "") || 0;
	const vCmp = compareVersionTuples(
		parseVersionTuple(devRelease.tag_name || devRelease.name),
		parseVersionTuple(stableRelease.tag_name || stableRelease.name)
	);
	if (devTime > 0 && stableTime > 0 && devTime !== stableTime) {
		if (devTime < stableTime && vCmp <= 0) {
			return false;
		}
		if (devTime > stableTime && vCmp >= 0) {
			return true;
		}
		return devTime > stableTime;
	}
	return vCmp > 0;
}

function classifyAssetPlatform(name) {
	const lower = String(name || "").toLowerCase();
	if (lower.includes("windows") || lower.endsWith(".exe") || lower.endsWith(".msi")) {
		return "windows";
	}
	if (lower.includes("linux") || lower.endsWith(".deb") || lower.endsWith(".rpm") || lower.endsWith(".appimage")) {
		return "linux";
	}
	if (lower.includes("macos") || lower.includes("darwin") || lower.endsWith(".dmg")) {
		return "macos";
	}
	return "cross";
}

function classifyAssetGroup(name) {
	const lower = String(name || "").toLowerCase();
	if (lower.includes("cluster-worker")) {
		return "cluster_worker";
	}
	if (lower.includes("headless-exporter")) {
		return "headless_exporter";
	}
	if (lower.includes("symbols")) {
		return "symbols";
	}
	if (
		lower.includes("runtime-data") ||
		lower.endsWith(".json") ||
		lower.endsWith(".txt")
	) {
		return "runtime_meta";
	}
	return "engine";
}

function platformLabel(plat) {
	if (plat === "windows") { return "Windows x64"; }
	if (plat === "linux") { return "Linux x64"; }
	if (plat === "macos") { return "macOS Universal"; }
	return "Cross-Platform";
}

function groupMeta(groupKey) {
	switch (groupKey) {
		case "engine":
			return {
				title: "Relativistic Engine",
				description: "Interactive desktop simulator, Vulkan compute renderer",
				icon: "resources/icon.png"
			};
		case "cluster_worker":
			return {
				title: "Cluster Worker",
				description: "Distributed compute node & Slurm worker daemon",
				icon: "resources/cluster_worker.png"
			};
		case "headless_exporter":
			return {
				title: "Headless Exporter",
				description: "CLI batch scenario renderer, FITS/HDF5/VTK exporter & analytical benchmarks",
				icon: "resources/headless_exporter.png"
			};
		case "runtime_meta":
			return {
				title: "Runtime Data & Verification",
				description: "Required Runtime-Data.zip archive, build manifest, SPDX SBOM & SHA-256 checksums",
				icon: ""
			};
		case "symbols":
			return {
				title: "Debug Symbols",
				description: "PDB, DWARF & dSYM symbol archives for crash diagnostics",
				icon: ""
			};
		default:
			return { title: "Other Assets", description: "", icon: "" };
	}
}

function pickRecommendedAsset(assets, clientPlat) {
	const engineAssets = (assets || []).filter((a) => classifyAssetGroup(a.name) === "engine");
	const pool = engineAssets.length > 0 ? engineAssets : (assets || []);
	if (pool.length === 0) {
		return null;
	}
	if (clientPlat === "windows") {
		return pool.find((a) => a.name.toLowerCase().endsWith("-setup.exe"))
			|| pool.find((a) => classifyAssetPlatform(a.name) === "windows")
			|| pool[0];
	}
	if (clientPlat === "linux") {
		return pool.find((a) => a.name.toLowerCase().endsWith(".deb"))
			|| pool.find((a) => classifyAssetPlatform(a.name) === "linux")
			|| pool[0];
	}
	if (clientPlat === "macos") {
		return pool.find((a) => a.name.toLowerCase().endsWith(".dmg"))
			|| pool.find((a) => classifyAssetPlatform(a.name) === "macos")
			|| pool[0];
	}
	return pool[0];
}

function parseAssetDetails(name) {
	const lower = String(name || "").toLowerCase();
	const plat = classifyAssetPlatform(name);

	let arch = "";
	if (lower.includes("universal")) { arch = "Universal (arm64 + x86_64)"; }
	else if (lower.includes("arm64") || lower.includes("aarch64")) { arch = "arm64 (Apple Silicon)"; }
	else if (lower.includes("x86_64") || lower.includes("amd64")) { arch = "x86_64"; }
	else if (lower.includes("x64")) { arch = "x64"; }

	let ext = "";
	if (lower.endsWith("-setup.exe")) { ext = "Setup (.exe)"; }
	else if (lower.endsWith(".exe")) { ext = "Executable (.exe)"; }
	else if (lower.endsWith(".deb")) { ext = "Debian (.deb)"; }
	else if (lower.endsWith(".rpm")) { ext = "RPM (.rpm)"; }
	else if (lower.endsWith(".dmg")) { ext = "Disk Image (.dmg)"; }
	else if (lower.endsWith(".tar.gz")) { ext = "Archive (.tar.gz)"; }
	else if (lower.endsWith(".zip")) { ext = "Archive (.zip)"; }
	else if (lower.endsWith(".json")) { ext = "JSON"; }
	else if (lower.endsWith(".txt")) { ext = "Text"; }

	let osLabel = "Cross-Platform";
	if (plat === "windows") {
		osLabel = arch ? `Windows (${arch})` : "Windows";
	} else if (plat === "linux") {
		osLabel = arch ? `Linux (${arch})` : "Linux";
	} else if (plat === "macos") {
		osLabel = arch ? `macOS · ${arch}` : "macOS";
	}

	let shortLabel = name;
	if (plat === "windows") {
		shortLabel = `Windows ${arch || "x64"} · ${ext || ".zip"}`;
	} else if (plat === "linux") {
		shortLabel = `Linux ${arch || "x64"} · ${ext || ".tar.gz"}`;
	} else if (plat === "macos") {
		const macArch = lower.includes("universal") ? "Universal" : lower.includes("arm64") ? "Apple Silicon (arm64)" : lower.includes("x86_64") ? "Intel (x86_64)" : "macOS";
		shortLabel = `macOS ${macArch} · ${ext || ".zip"}`;
	} else if (lower.includes("runtime-data")) {
		shortLabel = "Runtime-Data.zip";
	}

	return { plat, arch, ext, osLabel, shortLabel };
}

function formatShortLabel(name) {
	return parseAssetDetails(name).shortLabel;
}

const DOWNLOAD_ICON_SVG = iconSvg("download", 13);
const EXTERNAL_ICON_SVG = iconSvg("external", 12);
const GITHUB_ICON_SVG = iconSvg("github", 14);
const LINK_ICON_SVG = iconSvg("link", 13);
const CHECK_ICON_SVG = iconSvg("check", 13);

export class DownloadsController {
	constructor(callbacks = {}) {
		this.rootEl = document.getElementById("view-downloads");
		this.sidebarEl = document.getElementById("downloads-sidebar");
		this.navListEl = document.getElementById("downloads-nav-list");
		this.mainEl = document.getElementById("downloads-main");
		this.searchInput = document.getElementById("dl-search-input");
		this.platformSelect = document.getElementById("dl-platform-filter");
		this.typeSelect = document.getElementById("dl-type-filter");
		this.refreshBtn = document.getElementById("dl-refresh-btn");
		this.drawerBackdrop = document.getElementById("drawer-backdrop");

		this.onScroll = callbacks.onScroll || null;
		this.onTagChange = callbacks.onTagChange || null;
		this.loaded = false;
		this.loading = false;
		this.error = null;
		this.ownerRepo = "Wartets/Relativity-Simulator";
		this.branch = "main";
		this.releases = [];
		this.tags = [];
		this.platformFilter = detectClientPlatform();
		this.typeFilter = "all";
		this.searchQuery = "";
		this.selectedTag = "";
		this.collapsedGroups = {};
		this.assetSectionOpenState = {
			engine: true,
			runtime_meta: true,
			cluster_worker: false,
			headless_exporter: false,
			symbols: false,
			source_attestations: false
		};
		this.showAllReleases = false;
		this.showAllTags = false;
		this.quickSetupOs = detectClientPlatform() === "all" ? "linux" : detectClientPlatform();
		this.checksumsByTag = new Map();
		this.buildMetaByTag = new Map();
		this.controlsBound = false;
	}

	resetToInitialView() {
		this.selectedTag = "";
		if (this.loaded) {
			this.renderSidebar();
			this.renderMain();
		}
		if (this.mainEl) {
			this.mainEl.scrollTop = 0;
		}
	}

	bindControlsOnce() {
		if (this.controlsBound) {
			return;
		}
		this.controlsBound = true;

		if (this.platformSelect) {
			this.platformSelect.value = this.platformFilter;
			this.platformSelect.addEventListener("change", () => {
				this.platformFilter = this.platformSelect.value;
				this.renderMain();
			});
		}
		if (this.typeSelect) {
			this.typeSelect.addEventListener("change", () => {
				this.typeFilter = this.typeSelect.value;
				this.renderSidebar();
				this.renderMain();
			});
		}
		if (this.searchInput) {
			this.searchInput.addEventListener("input", () => {
				this.searchQuery = this.searchInput.value.trim().toLowerCase();
				this.renderSidebar();
				this.renderMain();
			});
		}
		if (this.refreshBtn) {
			this.refreshBtn.addEventListener("click", () => {
				this.load(true, this.selectedTag);
			});
		}
	}

	async resolveRepoMeta() {
		try {
			const depsJson = await fetchJsonFile("docs/dependencies.json");
			const git = depsJson && depsJson.metadata && depsJson.metadata.git;
			if (git) {
				if (git.remoteUrl) {
					this.ownerRepo = extractOwnerRepo(git.remoteUrl);
				}
				if (git.branch && git.branch !== "HEAD") {
					this.branch = git.branch;
				}
			}
		} catch {
			this.ownerRepo = extractOwnerRepo("");
		}
	}

	async load(forceRefresh = false, targetTag = "") {
		this.bindControlsOnce();
		this.selectedTag = this.resolveTagAlias(targetTag);
		if (this.loading) {
			return;
		}
		if (this.loaded && !forceRefresh) {
			this.renderSidebar();
			this.renderMain();
			if (this.mainEl && !this.selectedTag) {
				this.mainEl.scrollTop = 0;
			}
			return;
		}
		this.loading = true;
		this.error = null;
		this.renderLoading();

		try {
			await this.resolveRepoMeta();
			let loadedFromManifest = false;
			let releases = [];
			let tags = [];

			const manifestUrls = [
				`https://raw.githubusercontent.com/${this.ownerRepo}/badges/releases.json`,
				"docs/releases.json"
			];

			for (const url of manifestUrls) {
				try {
					const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
					const timer = ctrl ? setTimeout(() => ctrl.abort(), 7000) : null;
					const res = await fetch(url, {
						cache: forceRefresh ? "no-cache" : "default",
						signal: ctrl ? ctrl.signal : undefined
					});
					if (timer !== null) {
						clearTimeout(timer);
					}
					if (res.ok) {
						const data = await res.json();
						if (data && Array.isArray(data.releases)) {
							releases = data.releases;
							tags = Array.isArray(data.tags) ? data.tags : [];
							loadedFromManifest = true;
							break;
						}
					}
				} catch {}
			}

			try {
				const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
				const timer = ctrl ? setTimeout(() => ctrl.abort(), 8000) : null;
				const [relRes, tagRes] = await Promise.all([
					fetch(`https://api.github.com/repos/${this.ownerRepo}/releases?per_page=100`, { signal: ctrl ? ctrl.signal : undefined }),
					fetch(`https://api.github.com/repos/${this.ownerRepo}/tags?per_page=100`, { signal: ctrl ? ctrl.signal : undefined })
				]);
				if (timer !== null) {
					clearTimeout(timer);
				}
				if (relRes.ok) {
					const apiReleases = await relRes.json();
					if (Array.isArray(apiReleases)) {
						releases = apiReleases.filter((r) => !r.draft);
					}
				}
				if (tagRes.ok) {
					const apiTags = await tagRes.json();
					if (Array.isArray(apiTags)) {
						tags = apiTags.map((t) => ({
							name: t.name,
							commit_sha: (t.commit && t.commit.sha) || "",
							zipball_url: t.zipball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(t.name)}.zip`,
							tarball_url: t.tarball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(t.name)}.tar.gz`
						}));
					}
				}
			} catch (apiErr) {
				if (!loadedFromManifest) {
					this.error = apiErr.message || "Unable to reach GitHub Releases API.";
				}
			}

			releases.sort((a, b) => {
				const ta = Date.parse(a.published_at || a.created_at || "") || 0;
				const tb = Date.parse(b.published_at || b.created_at || "") || 0;
				return tb - ta;
			});

			this.releases = releases;
			this.tags = tags;
			this.loaded = true;
			this.selectedTag = this.resolveTagAlias(this.selectedTag);
			this.renderSidebar();
			this.renderMain();
		} finally {
			this.loading = false;
		}
	}

	resolveTagAlias(tag) {
		const lower = String(tag || "").trim().toLowerCase();
		if (!lower) {
			return "";
		}
		if (lower === "latest-dev" || lower === "latest-unstable" || lower === "dev" || lower === "unstable") {
			const { dev } = this.getLatestReleases();
			return dev ? dev.tag_name : "";
		}
		if (lower === "latest" || lower === "latest-stable" || lower === "stable") {
			const { stable } = this.getLatestReleases();
			return stable ? stable.tag_name : "";
		}
		return tag;
	}

	selectTag(tag) {
		this.selectedTag = this.resolveTagAlias(tag);
		if (this.onTagChange) {
			this.onTagChange(this.selectedTag);
		}
		this.renderSidebar();
		this.renderMain();
		if (this.mainEl) {
			this.mainEl.scrollTop = 0;
		}
		if (this.sidebarEl && this.sidebarEl.classList.contains("is-open")) {
			this.sidebarEl.classList.remove("is-open");
			if (this.drawerBackdrop) {
				this.drawerBackdrop.hidden = true;
			}
		}
	}

	getLatestReleases() {
		const stable = this.releases.find((r) => !r.prerelease) || null;
		const dev = this.releases.find((r) => r.prerelease || String(r.tag_name || "").startsWith("unstable")) || null;
		const devIsNewer = isDevNewerThanStable(dev, stable);
		return { stable, dev, devIsNewer };
	}

	filterAssets(assets) {
		const list = Array.isArray(assets) ? assets : [];
		return list.filter((a) => {
			const plat = classifyAssetPlatform(a.name);
			if (this.platformFilter !== "all" && plat !== "cross" && plat !== this.platformFilter) {
				return false;
			}
			if (this.searchQuery && !String(a.name || "").toLowerCase().includes(this.searchQuery)) {
				return false;
			}
			return true;
		});
	}

	renderSidebar() {
		if (!this.navListEl) {
			return;
		}
		const frag = document.createDocumentFragment();
		const overviewBtn = document.createElement("button");
		overviewBtn.type = "button";
		overviewBtn.className = `nav-item${this.selectedTag === "" ? " is-active" : ""}`;
		overviewBtn.textContent = "Overview & Latest";
		overviewBtn.addEventListener("click", () => this.selectTag(""));
		frag.appendChild(overviewBtn);

		const matchesQuery = (text) => !this.searchQuery || String(text || "").toLowerCase().includes(this.searchQuery);

		const stableList = this.releases.filter((r) => !r.prerelease && matchesQuery(`${r.tag_name} ${r.name} ${(r.assets || []).map((a) => a.name).join(" ")}`));
		const devList = this.releases.filter((r) => (r.prerelease || String(r.tag_name || "").startsWith("unstable")) && matchesQuery(`${r.tag_name} ${r.name} ${(r.assets || []).map((a) => a.name).join(" ")}`));
		const releaseTagSet = new Set(this.releases.map((r) => r.tag_name));
		const tagList = (this.typeFilter === "tags" ? this.tags : this.tags.filter((t) => !releaseTagSet.has(t.name)))
			.filter((t) => matchesQuery(`${t.name} ${t.commit_sha}`));

		const appendGroup = (groupKey, title, items, isTagOnly = false) => {
			if (items.length === 0) {
				return;
			}
			const isCollapsed = !this.searchQuery && Boolean(this.collapsedGroups[groupKey]);
			const toggle = document.createElement("button");
			toggle.type = "button";
			toggle.className = "nav-group-toggle";
			toggle.setAttribute("aria-expanded", isCollapsed ? "false" : "true");

			const labelSpan = document.createElement("span");
			labelSpan.textContent = `${title} (${items.length})`;
			const chevSpan = document.createElement("span");
			chevSpan.className = "nav-group-chevron";
			chevSpan.setAttribute("aria-hidden", "true");
			chevSpan.textContent = isCollapsed ? "+" : "-";
			toggle.appendChild(labelSpan);
			toggle.appendChild(chevSpan);

			const groupItems = document.createElement("div");
			groupItems.className = "nav-group-items";
			groupItems.hidden = isCollapsed;

			toggle.addEventListener("click", () => {
				const next = !groupItems.hidden;
				groupItems.hidden = next;
				toggle.setAttribute("aria-expanded", next ? "false" : "true");
				chevSpan.textContent = next ? "+" : "-";
				this.collapsedGroups[groupKey] = next;
			});

			for (const entry of items) {
				const tag = isTagOnly ? entry.name : entry.tag_name;
				const btn = document.createElement("button");
				btn.type = "button";
				btn.className = `nav-item${this.selectedTag === tag ? " is-active" : ""}`;
				btn.textContent = tag;
				btn.title = isTagOnly ? tag : (entry.name || tag);
				btn.addEventListener("click", () => this.selectTag(tag));
				groupItems.appendChild(btn);
			}

			frag.appendChild(toggle);
			frag.appendChild(groupItems);
		};

		if (this.typeFilter !== "dev" && this.typeFilter !== "tags") {
			appendGroup("stable", "Stable Releases", stableList, false);
		}
		if (this.typeFilter !== "stable" && this.typeFilter !== "tags") {
			appendGroup("dev", "Development Builds", devList, false);
		}
		if (this.typeFilter === "all" || this.typeFilter === "tags") {
			appendGroup("tags", this.typeFilter === "tags" ? "All Git Tags" : "Additional Tags", tagList, true);
		}

		this.navListEl.replaceChildren(frag);
	}

	renderLoading() {
		if (!this.mainEl) {
			return;
		}
		this.mainEl.innerHTML = `<div class="downloads-container"><div class="loading-indicator"><span class="loading-spinner" aria-hidden="true"></span><span>Loading releases and tags...</span></div></div>`;
	}

	renderTagLink(tagName) {
		const url = `https://github.com/${this.ownerRepo}/releases/tag/${encodeURIComponent(tagName)}`;
		return `<a class="dl-mono-link" href="${escapeHtml(url)}" target="_blank" rel="noopener noreferrer" title="View tag ${escapeHtml(tagName)} on GitHub"><code>${escapeHtml(tagName)}</code></a>`;
	}

	renderCommitLink(sha) {
		if (!sha) {
			return "";
		}
		const url = `https://github.com/${this.ownerRepo}/commit/${encodeURIComponent(sha)}`;
		return `<a class="dl-mono-link" href="${escapeHtml(url)}" target="_blank" rel="noopener noreferrer" title="View commit ${escapeHtml(sha)} on GitHub"><code>${escapeHtml(String(sha).slice(0, 7))}</code></a>`;
	}

	getAssetSha256(asset, tagName) {
		const digest = String((asset && asset.digest) || "");
		if (digest.startsWith("sha256:")) {
			return digest.slice(7);
		}
		const map = this.checksumsByTag.get(tagName);
		if (map && asset && asset.name && map.has(asset.name)) {
			return map.get(asset.name);
		}
		return "";
	}

	getQuickSetupCommands(release, osKey) {
		const ver = String((release && release.tag_name) || "").replace(/^unstable-v?/i, "").replace(/^v/i, "") || "0.5.4";
		if (osKey === "windows") {
			return [
				`Expand-Archive -Path "Relativity-Simulator_v${ver}_Windows-x64.zip" -DestinationPath ".\\Relativity-Simulator" -Force`,
				`Expand-Archive -Path "Relativity-Simulator_v${ver}_Runtime-Data.zip" -DestinationPath ".\\Relativity-Simulator" -Force`,
				`cd .\\Relativity-Simulator`,
				`.\\RelativisticEngine.exe`,
				`.\\HeadlessExporter.exe --validate-benchmarks`,
				`.\\ClusterWorker.exe --auth-token "<hex64>"`
			].join("\n");
		}
		if (osKey === "macos") {
			return [
				`mkdir -p Relativity-Simulator`,
				`unzip -o "Relativity-Simulator_v${ver}_macOS-universal.zip" -d Relativity-Simulator`,
				`unzip -o "Relativity-Simulator_v${ver}_Runtime-Data.zip" -d Relativity-Simulator`,
				`cd Relativity-Simulator`,
				`./RelativisticEngine`,
				`./HeadlessExporter --validate-benchmarks`,
				`./ClusterWorker --auth-token "<hex64>"`
			].join("\n");
		}
		return [
			`mkdir -p Relativity-Simulator`,
			`tar -xzf "Relativity-Simulator_v${ver}_Linux-x64.tar.gz" -C Relativity-Simulator`,
			`unzip -o "Relativity-Simulator_v${ver}_Runtime-Data.zip" -d Relativity-Simulator`,
			`cd Relativity-Simulator`,
			`./RelativisticEngine`,
			`./HeadlessExporter --validate-benchmarks`,
			`./ClusterWorker --auth-token "<hex64>"`
		].join("\n");
	}

	renderQuickSetup(release) {
		const osKey = this.quickSetupOs || "linux";
		const cmds = this.getQuickSetupCommands(release, osKey);
		let html = `<section class="dl-detail-section">`;
		html += `<h2 class="dl-detail-heading">Quick Setup</h2>`;
		html += `<div class="dl-quick-setup">`;
		html += `<div class="dl-quick-setup-head">`;
		html += `<div class="dl-platform-pills" role="group" aria-label="Select OS for Quick Setup">`;
		for (const [k, label] of [["windows", "Windows"], ["linux", "Linux"], ["macos", "macOS"]]) {
			html += `<button type="button" class="dl-pill-btn${osKey === k ? " is-active" : ""}" data-qs-os="${k}">${label}</button>`;
		}
		html += `</div>`;
		html += `<button type="button" class="btn-secondary btn-sm" id="dl-copy-qs-btn">Copy Commands</button>`;
		html += `</div>`;
		html += `<pre class="dl-quick-setup-code" id="dl-qs-code">${escapeHtml(cmds)}</pre>`;
		html += `</div></section>`;
		return html;
	}

	async ensureBuildMetaForRelease(release) {
		if (!release || this.buildMetaByTag.has(release.tag_name)) {
			return;
		}
		const assets = release.assets || [];
		const manifestAsset = assets.find((a) => /^build-manifest\.json$/i.test(a.name));
		const sbomAsset = assets.find((a) => /^sbom\.spdx\.json$/i.test(a.name));
		const noticesAsset = assets.find((a) => /^THIRD_PARTY_NOTICES\.txt$/i.test(a.name));
		const entry = { loaded: true, manifest: null, sbom: null, notices: "" };
		const fetchAsset = async (asset, asJson) => {
			if (!asset || !asset.browser_download_url) {
				return null;
			}
			try {
				const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
				const timer = ctrl ? setTimeout(() => ctrl.abort(), 6000) : null;
				const res = await fetch(asset.browser_download_url, { signal: ctrl ? ctrl.signal : undefined });
				if (timer !== null) {
					clearTimeout(timer);
				}
				if (!res.ok) {
					return null;
				}
				return asJson ? await res.json() : await res.text();
			} catch {
				return null;
			}
		};
		const [manifest, sbom, notices] = await Promise.all([
			fetchAsset(manifestAsset, true),
			fetchAsset(sbomAsset, true),
			sbomAsset ? Promise.resolve(null) : fetchAsset(noticesAsset, false)
		]);
		entry.manifest = manifest;
		entry.sbom = sbom;
		entry.notices = notices || "";
		this.buildMetaByTag.set(release.tag_name, entry);
		const container = document.getElementById("dl-build-meta-body");
		if (container && this.selectedTag === release.tag_name) {
			container.innerHTML = this.renderBuildMetaBody(release, entry);
		}
	}

	renderBuildMetaBody(release, entry) {
		if (!entry) {
			return `<div class="loading-indicator"><span class="loading-spinner" aria-hidden="true"></span><span>Loading build manifest &amp; SBOM...</span></div>`;
		}
		let html = "";
		if (entry.manifest && Array.isArray(entry.manifest.targets) && entry.manifest.targets.length > 0) {
			html += `<div class="dl-app-title">Build Toolchains (${escapeHtml(entry.manifest.product || "Relativity-Simulator")} v${escapeHtml(entry.manifest.version || "")})</div>`;
			html += `<div class="table-scroll-wrap"><table class="analysis-table"><thead><tr><th>Target</th><th>CMake</th><th>C++ Compiler</th><th>Vulkan SDK</th><th>Build Type</th><th>Options</th></tr></thead><tbody>`;
			for (const t of entry.manifest.targets) {
				const opts = t.options ? Object.entries(t.options).map(([k, v]) => `${k}=${v}`).join(", ") : "-";
				html += `<tr><td class="mono">${escapeHtml(t.target || "-")}</td><td class="mono">${escapeHtml(t.cmake_version || "-")}</td><td>${escapeHtml(t.cxx_compiler || "-")}</td><td class="mono">${escapeHtml(t.vulkan_sdk || "-")}</td><td>${escapeHtml(t.build_type || "-")}</td><td class="mono">${escapeHtml(opts)}</td></tr>`;
			}
			html += `</tbody></table></div>`;
		}
		if (entry.sbom && Array.isArray(entry.sbom.packages) && entry.sbom.packages.length > 0) {
			html += `<div class="dl-app-title">Third-Party Dependencies (${escapeHtml(entry.sbom.spdxVersion || "SPDX")})</div>`;
			html += `<div class="table-scroll-wrap"><table class="analysis-table"><thead><tr><th>Component</th><th>Version</th><th>License</th><th>Source</th></tr></thead><tbody>`;
			for (const pkg of entry.sbom.packages) {
				const url = pkg.downloadLocation || "";
				html += `<tr><td>${escapeHtml(pkg.name || "-")}</td><td class="mono">${escapeHtml(pkg.versionInfo || "-")}</td><td class="mono">${escapeHtml(pkg.licenseConcluded || pkg.licenseDeclared || "-")}</td><td class="mono">${/^https?:/i.test(url) ? `<a class="dl-ext-link" href="${escapeHtml(url)}" target="_blank" rel="noopener noreferrer">${escapeHtml(url)}</a>` : escapeHtml(url || "-")}</td></tr>`;
			}
			html += `</tbody></table></div>`;
		} else if (entry.notices) {
			html += `<div class="dl-app-title">Third-Party Notices</div><pre class="analysis-report-box">${escapeHtml(entry.notices)}</pre>`;
		}
		if (!html) {
			const manifestAsset = (release.assets || []).find((a) => /^build-manifest\.json$/i.test(a.name));
			const sbomAsset = (release.assets || []).find((a) => /^sbom\.spdx\.json$/i.test(a.name));
			const noticesAsset = (release.assets || []).find((a) => /^THIRD_PARTY_NOTICES\.txt$/i.test(a.name));
			html += `<div class="analysis-empty">Direct browser fetch blocked or unavailable for release metadata. Download directly: `;
			const links = [manifestAsset, sbomAsset, noticesAsset].filter(Boolean).map((a) => `<a class="dl-ext-link" href="${escapeHtml(a.browser_download_url)}" download="${escapeHtml(a.name)}">${escapeHtml(a.name)}</a>`);
			html += (links.length > 0 ? links.join(" | ") : "No metadata assets attached.") + `</div>`;
		}
		return html;
	}

	async ensureChecksumsForRelease(release) {
		if (!release || this.checksumsByTag.has(release.tag_name)) {
			return;
		}
		const shaAsset = (release.assets || []).find((a) => /^sha256sums\.txt$/i.test(a.name));
		if (!shaAsset || !shaAsset.browser_download_url) {
			this.checksumsByTag.set(release.tag_name, new Map());
			return;
		}
		try {
			const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
			const timer = ctrl ? setTimeout(() => ctrl.abort(), 5000) : null;
			const res = await fetch(shaAsset.browser_download_url, { signal: ctrl ? ctrl.signal : undefined });
			if (timer !== null) {
				clearTimeout(timer);
			}
			const map = new Map();
			if (res.ok) {
				const text = await res.text();
				for (const line of text.split(/\r?\n/)) {
					const m = line.match(/^([a-fA-F0-9]{64})\s+\*?(.+?)\s*$/);
					if (m) {
						map.set(m[2].trim(), m[1].toLowerCase());
					}
				}
			}
			this.checksumsByTag.set(release.tag_name, map);
			if (this.selectedTag === release.tag_name && map.size > 0) {
				this.renderMain();
			}
		} catch {
			this.checksumsByTag.set(release.tag_name, new Map());
		}
	}

	renderFeaturedCard(title, release, noticeHtml = "") {
		const clientPlat = this.platformFilter !== "all" ? this.platformFilter : detectClientPlatform();
		let html = `<section class="dl-featured-card">`;
		html += `<div class="dl-featured-head">`;
		html += `<div class="dl-featured-kicker">${escapeHtml(title)}</div>`;
		html += `<h2 class="dl-featured-version">${release ? escapeHtml(release.name || release.tag_name) : "Unavailable"}</h2>`;
		if (release) {
			html += `<div class="dl-featured-meta"><span>Tag ${this.renderTagLink(release.tag_name)}</span><span>${escapeHtml(formatDate(release.published_at || release.created_at))}</span>${release.target_commitish ? `<span>Commit ${this.renderCommitLink(release.target_commitish)}</span>` : ""}</div>`;
		}
		html += `</div>`;

		if (noticeHtml) {
			html += noticeHtml;
		}

		if (!release) {
			html += `<div class="analysis-empty">No release published yet. <a class="dl-ext-link" href="https://github.com/${escapeHtml(this.ownerRepo)}/releases" target="_blank" rel="noopener noreferrer">Browse GitHub Releases ${EXTERNAL_ICON_SVG}</a></div>`;
			html += `</section>`;
			return html;
		}

		const assets = this.filterAssets(release.assets);
		const recommended = pickRecommendedAsset(assets, clientPlat);

		if (recommended) {
			html += `<div class="dl-primary-cta">`;
			html += `<a class="dl-btn-primary" href="${escapeHtml(recommended.browser_download_url)}" download="${escapeHtml(recommended.name)}" rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Download ${escapeHtml(formatShortLabel(recommended.name))}</span><span class="dl-btn-primary-size">${escapeHtml(formatBytes(recommended.size))}</span></a>`;
			html += `</div>`;
		}

		const groups = { engine: [], cluster_worker: [], headless_exporter: [] };
		for (const a of assets) {
			const g = classifyAssetGroup(a.name);
			if (groups[g]) {
				groups[g].push(a);
			}
		}

		const renderAppBlock = (gKey, items) => {
			const meta = groupMeta(gKey);
			let block = `<div class="dl-app-block">`;
			block += `<div class="dl-app-head">`;
			block += `<img src="${escapeHtml(meta.icon)}" alt="" class="dl-app-icon" width="24" height="24">`;
			block += `<div class="dl-app-info"><div class="dl-app-title">${escapeHtml(meta.title)}</div><div class="dl-app-desc">${escapeHtml(meta.description)}</div></div>`;
			block += `</div>`;
			block += `<div class="dl-file-links">`;
			for (const a of items) {
				const sha = this.getAssetSha256(a, release.tag_name);
				const tip = sha ? `${a.name} | SHA-256: ${sha}` : a.name;
				block += `<a class="dl-file-btn" href="${escapeHtml(a.browser_download_url)}" download="${escapeHtml(a.name)}" rel="noopener noreferrer" title="${escapeHtml(tip)}">${DOWNLOAD_ICON_SVG}<span>${escapeHtml(formatShortLabel(a.name))}</span><span class="dl-file-size">${escapeHtml(formatBytes(a.size))}</span></a>`;
			}
			block += `</div></div>`;
			return block;
		};

		html += `<div class="dl-featured-apps">`;
		if (groups.engine.length > 0) {
			html += renderAppBlock("engine", groups.engine);
		}
		const secondaryCount = groups.cluster_worker.length + groups.headless_exporter.length;
		if (secondaryCount > 0) {
			const autoOpen = Boolean(this.searchQuery);
			html += `<details class="dl-featured-collapse"${autoOpen ? " open" : ""}>`;
			html += `<summary class="dl-featured-collapse-summary">Standalone Tools (${secondaryCount} packages: Cluster Worker &amp; Headless Exporter)</summary>`;
			html += `<div class="dl-featured-collapse-body">`;
			if (groups.cluster_worker.length > 0) {
				html += renderAppBlock("cluster_worker", groups.cluster_worker);
			}
			if (groups.headless_exporter.length > 0) {
				html += renderAppBlock("headless_exporter", groups.headless_exporter);
			}
			html += `</div></details>`;
		}
		html += `</div>`;

		const runtimeAsset = (release.assets || []).find((a) => /runtime-data/i.test(a.name));
		const manifestAsset = (release.assets || []).find((a) => /^build-manifest\.json$/i.test(a.name));
		const shaAsset = (release.assets || []).find((a) => /^sha256sums\.txt$/i.test(a.name));

		if (runtimeAsset || manifestAsset || shaAsset) {
			html += `<div class="dl-app-block">`;
			html += `<div class="dl-app-title">Runtime Data &amp; Verification</div>`;
			html += `<div class="dl-file-links">`;
			if (runtimeAsset) {
				html += `<a class="dl-file-btn" href="${escapeHtml(runtimeAsset.browser_download_url)}" download="${escapeHtml(runtimeAsset.name)}" rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Runtime-Data.zip</span><span class="dl-file-size">${escapeHtml(formatBytes(runtimeAsset.size))}</span></a>`;
			}
			if (manifestAsset) {
				html += `<a class="dl-file-btn" href="${escapeHtml(manifestAsset.browser_download_url)}" download="${escapeHtml(manifestAsset.name)}" rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>build-manifest.json</span><span class="dl-file-size">${escapeHtml(formatBytes(manifestAsset.size))}</span></a>`;
			}
			if (shaAsset) {
				html += `<a class="dl-file-btn" href="${escapeHtml(shaAsset.browser_download_url)}" download="${escapeHtml(shaAsset.name)}" rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>SHA256SUMS.txt</span></a>`;
			}
			html += `</div></div>`;
		}

		html += `<div class="dl-featured-footer">`;
		html += `<button type="button" class="dl-details-link" data-select-tag="${escapeHtml(release.tag_name)}"><span class="dl-details-label">Release notes &amp; all ${(release.assets || []).length} files</span><span class="dl-details-arrow" aria-hidden="true">&rarr;</span></button>`;
		html += `<div class="dl-featured-footer-actions">`;
		html += `<button type="button" class="doc-action-icon" data-copy-tag-link="${escapeHtml(release.tag_name)}" aria-label="Copy link to ${escapeHtml(release.tag_name)}" title="Copy link to ${escapeHtml(release.tag_name)}">${LINK_ICON_SVG}</button>`;
		html += `<a class="doc-action-icon" href="${escapeHtml(release.html_url)}" target="_blank" rel="noopener noreferrer" aria-label="View release on GitHub" title="View release on GitHub">${GITHUB_ICON_SVG}</a>`;
		html += `</div></div>`;
		html += `</section>`;
		return html;
	}

	renderAssetSection(groupKey, items, tagName) {
		if (!items || items.length === 0) {
			return "";
		}
		const meta = groupMeta(groupKey);
		const totalGroupSize = items.reduce((acc, a) => acc + Number(a.size || 0), 0);
		const isOpen = Boolean(this.searchQuery) || Boolean(this.assetSectionOpenState[groupKey]);
		let html = `<details class="dl-asset-details" data-asset-group="${escapeHtml(groupKey)}"${isOpen ? " open" : ""}>`;
		html += `<summary class="dl-asset-details-summary">`;
		html += `<div class="dl-asset-group-head">`;
		if (meta.icon) {
			html += `<img src="${escapeHtml(meta.icon)}" alt="" class="dl-app-icon" width="24" height="24">`;
		}
		html += `<div><div class="dl-app-title">${escapeHtml(meta.title)}</div><div class="dl-app-desc">${escapeHtml(meta.description)}</div></div>`;
		html += `</div>`;
		html += `<span class="dl-asset-group-badge">${items.length} ${items.length === 1 ? "file" : "files"}${totalGroupSize > 0 ? ` · ${escapeHtml(formatBytes(totalGroupSize))}` : ""}</span>`;
		html += `</summary>`;
		html += `<div class="dl-asset-table">`;
		for (const a of items) {
			const details = parseAssetDetails(a.name);
			const dlCount = Number(a.download_count || 0);
			const sha = this.getAssetSha256(a, tagName);
			html += `<div class="dl-asset-row">`;
			html += `<div class="dl-asset-primary">`;
			html += `<a class="dl-asset-download" href="${escapeHtml(a.browser_download_url)}" download="${escapeHtml(a.name)}" rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>${escapeHtml(a.name)}</span></a>`;
			html += `<span class="dl-os-tag">${escapeHtml(details.osLabel)}</span>`;
			html += `</div>`;
			html += `<div class="dl-asset-row-meta">`;
			if (sha) {
				html += `<button type="button" class="dl-sha-btn" data-copy-sha="${escapeHtml(sha)}" title="Copy SHA-256: ${escapeHtml(sha)}">sha256:${escapeHtml(sha.slice(0, 10))}</button>`;
			}
			html += `<span>${escapeHtml(formatBytes(a.size))}</span>`;
			if (dlCount > 0) {
				html += `<span>${dlCount.toLocaleString("en-US")} dl</span>`;
			}
			html += `</div></div>`;
		}
		html += `</div></details>`;
		return html;
	}

	renderReleaseDetail(release) {
		const isDev = Boolean(release.prerelease || String(release.tag_name || "").startsWith("unstable"));
		const { stable } = this.getLatestReleases();
		const isOlderDev = isDev && stable && !isDevNewerThanStable(release, stable);
		const assets = this.filterAssets(release.assets);
		const relIndex = this.releases.findIndex((r) => r.tag_name === release.tag_name);
		const newerRel = relIndex > 0 ? this.releases[relIndex - 1] : null;
		const olderRel = relIndex >= 0 && relIndex < this.releases.length - 1 ? this.releases[relIndex + 1] : null;
		const totalDownloads = (release.assets || []).reduce((acc, a) => acc + Number(a.download_count || 0), 0);
		const totalSize = (release.assets || []).reduce((acc, a) => acc + Number(a.size || 0), 0);
		const clientPlat = this.platformFilter !== "all" ? this.platformFilter : detectClientPlatform();
		const recommended = pickRecommendedAsset(assets, clientPlat);

		let html = `<div class="dl-detail-nav">`;
		html += `<button type="button" class="btn-secondary dl-back-btn" data-select-tag="">&larr; Back to All Downloads</button>`;
		html += `<div class="toolbar-group">`;
		if (newerRel) {
			html += `<button type="button" class="btn-secondary btn-sm" data-select-tag="${escapeHtml(newerRel.tag_name)}">&larr; ${escapeHtml(newerRel.tag_name)}</button>`;
		}
		if (olderRel) {
			html += `<button type="button" class="btn-secondary btn-sm" data-select-tag="${escapeHtml(olderRel.tag_name)}">${escapeHtml(olderRel.tag_name)} &rarr;</button>`;
		}
		html += `</div></div>`;

		html += `<div class="dl-detail-header">`;
		html += `<div class="dl-detail-title-row">`;
		html += `<h1 class="dl-detail-title">${escapeHtml(release.name || release.tag_name)}</h1>`;
		html += `<span class="analysis-badge ${isDev ? (isOlderDev ? "analysis-badge-warn" : "analysis-badge-error") : "analysis-badge-ok"}">${isDev ? (isOlderDev ? "Unstable (Older than Stable)" : "Development / Unstable") : "Stable Release"}</span>`;
		html += `</div>`;

		html += `<div class="dl-detail-summary-grid">`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Tag</span><span class="dl-summary-value">${this.renderTagLink(release.tag_name)}</span></div>`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Commit</span><span class="dl-summary-value">${release.target_commitish ? this.renderCommitLink(release.target_commitish) : "-"}</span></div>`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Published</span><span class="dl-summary-value">${escapeHtml(formatDate(release.published_at || release.created_at))}</span></div>`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Artifacts</span><span class="dl-summary-value">${(release.assets || []).length} files (${escapeHtml(formatBytes(totalSize))})</span></div>`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Downloads</span><span class="dl-summary-value">${totalDownloads.toLocaleString("en-US")}</span></div>`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Provenance</span><span class="dl-summary-value"><a class="dl-ext-link" href="https://github.com/${escapeHtml(this.ownerRepo)}/attestations" target="_blank" rel="noopener noreferrer">Release Attestations ${EXTERNAL_ICON_SVG}</a></span></div>`;
		html += `</div>`;

		html += `<div class="dl-detail-actions">`;
		if (recommended) {
			html += `<a class="dl-btn-primary dl-btn-inline" href="${escapeHtml(recommended.browser_download_url)}" download="${escapeHtml(recommended.name)}" rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Download ${escapeHtml(formatShortLabel(recommended.name))}</span><span class="dl-btn-primary-size">${escapeHtml(formatBytes(recommended.size))}</span></a>`;
		}
		html += `<button type="button" class="doc-action-icon" data-copy-tag-link="${escapeHtml(release.tag_name)}" aria-label="Copy link to ${escapeHtml(release.tag_name)}" title="Copy link to ${escapeHtml(release.tag_name)}">${LINK_ICON_SVG}</button>`;
		html += `<a class="doc-action-icon" href="${escapeHtml(release.html_url)}" target="_blank" rel="noopener noreferrer" aria-label="View release on GitHub" title="View release on GitHub">${GITHUB_ICON_SVG}</a>`;
		html += `<a class="dl-ext-link" href="https://github.com/${escapeHtml(this.ownerRepo)}/tree/${encodeURIComponent(release.tag_name)}" target="_blank" rel="noopener noreferrer">Source Tree ${EXTERNAL_ICON_SVG}</a>`;
		html += `</div>`;
		html += `</div>`;

		if (isOlderDev && stable) {
			html += `<div class="dl-notice dl-notice-warn">This development build (${this.renderTagLink(release.tag_name)}) is older than the latest stable release (${this.renderTagLink(stable.tag_name)}). <button type="button" class="node-jump-btn" data-select-tag="${escapeHtml(stable.tag_name)}">Open ${escapeHtml(stable.tag_name)}</button></div>`;
		}

		const groups = { engine: [], cluster_worker: [], headless_exporter: [], runtime_meta: [], symbols: [] };
		for (const a of assets) {
			groups[classifyAssetGroup(a.name)].push(a);
		}

		html += `<section class="dl-detail-section">`;
		html += `<div class="dl-detail-section-bar">`;
		html += `<h2 class="dl-detail-heading">Assets &amp; Artifacts (${assets.length} shown / ${(release.assets || []).length} total)</h2>`;
		html += `<div class="dl-platform-pills" role="group" aria-label="Filter assets by platform">`;
		for (const [pKey, pLabel] of [["all", "All"], ["windows", "Windows"], ["linux", "Linux"], ["macos", "macOS"]]) {
			html += `<button type="button" class="dl-pill-btn${this.platformFilter === pKey ? " is-active" : ""}" data-dl-platform="${pKey}">${pLabel}</button>`;
		}
		html += `<button type="button" class="btn-secondary btn-sm" id="dl-toggle-all-groups">Expand All</button>`;
		html += `</div></div>`;
		if (assets.length === 0) {
			html += `<div class="analysis-empty">No files match the current platform or search filter.</div>`;
		} else {
			for (const gKey of ["engine", "runtime_meta", "cluster_worker", "headless_exporter", "symbols"]) {
				html += this.renderAssetSection(gKey, groups[gKey], release.tag_name);
			}
		}

		const zipUrl = release.zipball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(release.tag_name)}.zip`;
		const tarUrl = release.tarball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(release.tag_name)}.tar.gz`;
		const srcOpen = Boolean(this.searchQuery) || Boolean(this.assetSectionOpenState.source_attestations);
		html += `<details class="dl-asset-details" data-asset-group="source_attestations"${srcOpen ? " open" : ""}>`;
		html += `<summary class="dl-asset-details-summary">`;
		html += `<div class="dl-asset-group-head"><div><div class="dl-app-title">Source Code &amp; Attestations</div><div class="dl-app-desc">Tagged source snapshots and GitHub build provenance</div></div></div>`;
		html += `<span class="dl-asset-group-badge">3 items</span>`;
		html += `</summary>`;
		html += `<div class="dl-asset-table">`;
		html += `<div class="dl-asset-row"><div class="dl-asset-primary"><a class="dl-asset-download" href="${escapeHtml(zipUrl)}" download rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Source code (zip)</span></a><span class="dl-os-tag">Source Archive</span></div><div class="dl-asset-row-meta"><span>Tag ${escapeHtml(release.tag_name)}</span></div></div>`;
		html += `<div class="dl-asset-row"><div class="dl-asset-primary"><a class="dl-asset-download" href="${escapeHtml(tarUrl)}" download rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Source code (tar.gz)</span></a><span class="dl-os-tag">Source Archive</span></div><div class="dl-asset-row-meta"><span>Tag ${escapeHtml(release.tag_name)}</span></div></div>`;
		html += `<div class="dl-asset-row"><div class="dl-asset-primary"><a class="dl-asset-download" href="https://github.com/${escapeHtml(this.ownerRepo)}/attestations" target="_blank" rel="noopener noreferrer">${EXTERNAL_ICON_SVG}<span>Release attestation (json)</span></a><span class="dl-os-tag">SLSA Provenance</span></div><div class="dl-asset-row-meta"><span>GitHub Attestations</span></div></div>`;
		html += `</div></details>`;
		html += `</section>`;

		const hasBuildMeta = (release.assets || []).some((a) => /^(?:build-manifest\.json|sbom\.spdx\.json|THIRD_PARTY_NOTICES\.txt)$/i.test(a.name));
		if (hasBuildMeta) {
			const cachedMeta = this.buildMetaByTag.get(release.tag_name) || null;
			html += `<section class="dl-detail-section">`;
			html += `<details class="dl-asset-details" id="dl-build-meta-details" data-meta-tag="${escapeHtml(release.tag_name)}">`;
			html += `<summary class="dl-asset-details-summary">`;
			html += `<div class="dl-asset-group-head"><div><div class="dl-app-title">Build Environment &amp; Third-Party Dependencies</div><div class="dl-app-desc">Compiler toolchains, CMake/Vulkan SDK versions, and SPDX SBOM</div></div></div>`;
			html += `<span class="dl-asset-group-badge">Manifest &amp; SBOM</span>`;
			html += `</summary>`;
			html += `<div class="dl-meta-details-body" id="dl-build-meta-body">${this.renderBuildMetaBody(release, cachedMeta)}</div>`;
			html += `</details></section>`;
		}

		html += this.renderQuickSetup(release);

		if (release.body && release.body.trim()) {
			const rendered = renderMarkdownDocument(release.body, "README.md", `https://github.com/${this.ownerRepo}`);
			html += `<section class="dl-detail-section">`;
			html += `<h2 class="dl-detail-heading">Release Notes &amp; Commits</h2>`;
			html += `<div class="markdown-body dl-release-notes">${rendered.html}</div>`;
			html += `</section>`;
		}

		this.ensureChecksumsForRelease(release);
		return html;
	}

	renderTagDetail(tagObj) {
		const zipUrl = tagObj.zipball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(tagObj.name)}.zip`;
		const tarUrl = tagObj.tarball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(tagObj.name)}.tar.gz`;
		const tagUrl = `https://github.com/${this.ownerRepo}/releases/tag/${encodeURIComponent(tagObj.name)}`;

		let html = `<div class="dl-detail-nav"><button type="button" class="btn-secondary dl-back-btn" data-select-tag="">&larr; Back to All Downloads</button></div>`;
		html += `<div class="dl-detail-header">`;
		html += `<h1 class="dl-detail-title">${escapeHtml(tagObj.name)}</h1>`;
		html += `<div class="dl-detail-summary-grid">`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Tag</span><span class="dl-summary-value">${this.renderTagLink(tagObj.name)}</span></div>`;
		html += `<div class="dl-summary-item"><span class="dl-summary-label">Commit</span><span class="dl-summary-value">${tagObj.commit_sha ? this.renderCommitLink(tagObj.commit_sha) : "-"}</span></div>`;
		html += `</div>`;
		html += `<div class="dl-detail-actions">`;
		html += `<a class="btn-secondary link-btn" href="${escapeHtml(tagUrl)}" target="_blank" rel="noopener noreferrer">View Tag on GitHub ${EXTERNAL_ICON_SVG}</a>`;
		html += `<a class="btn-secondary link-btn" href="https://github.com/${escapeHtml(this.ownerRepo)}/tree/${encodeURIComponent(tagObj.name)}" target="_blank" rel="noopener noreferrer">Browse Source Tree ${EXTERNAL_ICON_SVG}</a>`;
		html += `</div></div>`;

		html += `<section class="dl-detail-section">`;
		html += `<h2 class="dl-detail-heading">Source Archives</h2>`;
		html += `<div class="dl-asset-table">`;
		html += `<div class="dl-asset-row"><div class="dl-asset-primary"><a class="dl-asset-download" href="${escapeHtml(zipUrl)}" download rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Source code (zip)</span></a><span class="dl-os-tag">ZIP Archive</span></div></div>`;
		html += `<div class="dl-asset-row"><div class="dl-asset-primary"><a class="dl-asset-download" href="${escapeHtml(tarUrl)}" download rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>Source code (tar.gz)</span></a><span class="dl-os-tag">Gzipped Tarball</span></div></div>`;
		html += `</div></section>`;
		return html;
	}

	renderOverview() {
		const { stable, dev, devIsNewer } = this.getLatestReleases();
		let html = "";

		if (this.error && this.releases.length === 0) {
			html += `<div class="load-error-panel"><div class="load-error-title">Unable to fetch release catalog</div><div class="load-error-details">${escapeHtml(this.error)}</div><div class="load-error-actions"><button type="button" id="dl-retry-btn" class="btn-secondary btn-sm">Retry</button><a class="btn-secondary btn-sm link-btn" href="https://github.com/${escapeHtml(this.ownerRepo)}/releases" target="_blank" rel="noopener noreferrer">Open GitHub Releases ${EXTERNAL_ICON_SVG}</a></div></div>`;
		}

		let devNoticeHtml = "";
		if (dev && stable && !devIsNewer) {
			devNoticeHtml = `<div class="dl-notice dl-notice-warn">This development build (<code>${escapeHtml(dev.tag_name)}</code>) is older than the current stable release (<code>${escapeHtml(stable.tag_name)}</code>).</div>`;
		}

		html += `<div class="dl-featured-grid">`;
		html += this.renderFeaturedCard("Latest Stable Release", stable);
		html += this.renderFeaturedCard("Latest Development Build", dev, devNoticeHtml);
		html += `</div>`;

		const filteredReleases = this.releases.filter((r) => {
			if (this.typeFilter === "stable" && r.prerelease) { return false; }
			if (this.typeFilter === "dev" && !r.prerelease) { return false; }
			if (this.typeFilter === "tags") { return false; }
			if (this.searchQuery) {
				const hay = `${r.tag_name} ${r.name} ${(r.assets || []).map((a) => a.name).join(" ")}`.toLowerCase();
				if (!hay.includes(this.searchQuery)) {
					return false;
				}
			}
			return true;
		});

		if (this.typeFilter !== "tags" && filteredReleases.length > 0) {
			const releaseLimit = this.showAllReleases || this.searchQuery ? filteredReleases.length : 12;
			const visibleReleases = filteredReleases.slice(0, releaseLimit);
			html += `<section class="dl-detail-section">`;
			html += `<div class="dl-detail-section-bar"><h2 class="dl-detail-heading">All Releases (${filteredReleases.length})</h2>`;
			if (!this.searchQuery && filteredReleases.length > 12) {
				html += `<button type="button" class="btn-secondary btn-sm" id="dl-toggle-all-releases">${this.showAllReleases ? "Show Recent (12)" : `Show All (${filteredReleases.length})`}</button>`;
			}
			html += `</div>`;
			html += `<div class="table-scroll-wrap"><table class="analysis-table"><thead><tr><th>Version</th><th>Tag</th><th>Commit</th><th>Channel</th><th>Published</th><th class="num">Files</th><th>Action</th></tr></thead><tbody>`;
			for (const r of visibleReleases) {
				const isDev = Boolean(r.prerelease || String(r.tag_name || "").startsWith("unstable"));
				const isOlderDev = isDev && stable && !isDevNewerThanStable(r, stable);
				html += `<tr>`;
				html += `<td><button type="button" class="node-jump-btn" data-select-tag="${escapeHtml(r.tag_name)}">${escapeHtml(r.name || r.tag_name)}</button></td>`;
				html += `<td class="mono">${this.renderTagLink(r.tag_name)}</td>`;
				html += `<td class="mono">${r.target_commitish ? this.renderCommitLink(r.target_commitish) : "-"}</td>`;
				html += `<td>${isDev ? (isOlderDev ? "Unstable (Older)" : "Unstable") : "Stable"}</td>`;
				html += `<td class="mono">${escapeHtml(formatDate(r.published_at || r.created_at))}</td>`;
				html += `<td class="num">${(r.assets || []).length}</td>`;
				html += `<td><button type="button" class="btn-secondary btn-sm" data-select-tag="${escapeHtml(r.tag_name)}">Details</button></td>`;
				html += `</tr>`;
			}
			html += `</tbody></table></div></section>`;
		}

		const releaseTagSet = new Set(this.releases.map((r) => r.tag_name));
		const filteredTags = (this.typeFilter === "tags" ? this.tags : this.tags.filter((t) => !releaseTagSet.has(t.name)))
			.filter((t) => !this.searchQuery || `${t.name} ${t.commit_sha}`.toLowerCase().includes(this.searchQuery));

		if (filteredTags.length > 0) {
			const tagLimit = this.showAllTags || this.searchQuery ? filteredTags.length : 12;
			const visibleTags = filteredTags.slice(0, tagLimit);
			html += `<section class="dl-detail-section">`;
			html += `<div class="dl-detail-section-bar"><h2 class="dl-detail-heading">${this.typeFilter === "tags" ? "All Git Tags" : "Additional Tags"} (${filteredTags.length})</h2>`;
			if (!this.searchQuery && filteredTags.length > 12) {
				html += `<button type="button" class="btn-secondary btn-sm" id="dl-toggle-all-tags">${this.showAllTags ? "Show Recent (12)" : `Show All (${filteredTags.length})`}</button>`;
			}
			html += `</div>`;
			html += `<div class="table-scroll-wrap"><table class="analysis-table"><thead><tr><th>Tag</th><th>Commit</th><th>Source Archives</th></tr></thead><tbody>`;
			for (const t of visibleTags) {
				const zipUrl = t.zipball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(t.name)}.zip`;
				const tarUrl = t.tarball_url || `https://github.com/${this.ownerRepo}/archive/refs/tags/${encodeURIComponent(t.name)}.tar.gz`;
				html += `<tr>`;
				html += `<td class="mono">${this.renderTagLink(t.name)}</td>`;
				html += `<td class="mono">${t.commit_sha ? this.renderCommitLink(t.commit_sha) : "-"}</td>`;
				html += `<td><div class="toolbar-group"><a class="dl-file-btn" href="${escapeHtml(zipUrl)}" download rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>.zip</span></a><a class="dl-file-btn" href="${escapeHtml(tarUrl)}" download rel="noopener noreferrer">${DOWNLOAD_ICON_SVG}<span>.tar.gz</span></a><button type="button" class="btn-secondary btn-sm" data-select-tag="${escapeHtml(t.name)}">Details</button></div></td>`;
				html += `</tr>`;
			}
			html += `</tbody></table></div></section>`;
		}

		return html;
	}

	renderMain() {
		if (!this.mainEl) {
			return;
		}
		let bodyHtml = "";
		if (this.selectedTag) {
			const rel = this.releases.find((r) => r.tag_name === this.selectedTag);
			if (rel) {
				bodyHtml = this.renderReleaseDetail(rel);
			} else {
				const tagObj = this.tags.find((t) => t.name === this.selectedTag);
				bodyHtml = tagObj ? this.renderTagDetail(tagObj) : this.renderOverview();
			}
		} else {
			bodyHtml = this.renderOverview();
		}
		this.mainEl.innerHTML = `<div class="downloads-container">${bodyHtml}</div>`;
		this.bindMainEvents();
	}

	bindMainEvents() {
		const retryBtn = document.getElementById("dl-retry-btn");
		if (retryBtn) {
			retryBtn.addEventListener("click", () => this.load(true, this.selectedTag));
		}
		for (const btn of this.mainEl.querySelectorAll("[data-select-tag]")) {
			btn.addEventListener("click", () => {
				this.selectTag(btn.dataset.selectTag || "");
			});
		}
		for (const btn of this.mainEl.querySelectorAll("[data-dl-platform]")) {
			btn.addEventListener("click", () => {
				this.platformFilter = btn.dataset.dlPlatform || "all";
				if (this.platformSelect) {
					this.platformSelect.value = this.platformFilter;
				}
				this.renderMain();
			});
		}
		for (const det of this.mainEl.querySelectorAll("details.dl-asset-details[data-asset-group]")) {
			det.addEventListener("toggle", () => {
				const grp = det.dataset.assetGroup;
				if (grp) {
					this.assetSectionOpenState[grp] = det.open;
				}
			});
		}
		const buildMetaDet = document.getElementById("dl-build-meta-details");
		if (buildMetaDet) {
			buildMetaDet.addEventListener("toggle", () => {
				if (buildMetaDet.open) {
					const rel = this.releases.find((r) => r.tag_name === buildMetaDet.dataset.metaTag);
					if (rel) {
						this.ensureBuildMetaForRelease(rel);
					}
				}
			});
		}
		for (const btn of this.mainEl.querySelectorAll("[data-qs-os]")) {
			btn.addEventListener("click", () => {
				this.quickSetupOs = btn.dataset.qsOs || "linux";
				const rel = this.releases.find((r) => r.tag_name === this.selectedTag);
				if (rel) {
					const codeEl = document.getElementById("dl-qs-code");
					if (codeEl) {
						codeEl.textContent = this.getQuickSetupCommands(rel, this.quickSetupOs);
					}
					for (const b of this.mainEl.querySelectorAll("[data-qs-os]")) {
						b.classList.toggle("is-active", b.dataset.qsOs === this.quickSetupOs);
					}
				}
			});
		}
		const copyQsBtn = document.getElementById("dl-copy-qs-btn");
		if (copyQsBtn) {
			copyQsBtn.addEventListener("click", async () => {
				const codeEl = document.getElementById("dl-qs-code");
				if (codeEl && navigator.clipboard) {
					try {
						await navigator.clipboard.writeText(codeEl.textContent || "");
						copyQsBtn.textContent = "Copied";
						setTimeout(() => { copyQsBtn.textContent = "Copy Commands"; }, 1200);
					} catch {}
				}
			});
		}
		const toggleGroupsBtn = document.getElementById("dl-toggle-all-groups");
		if (toggleGroupsBtn) {
			const detailsList = Array.from(this.mainEl.querySelectorAll("details.dl-asset-details"));
			const allOpen = detailsList.length > 0 && detailsList.every((d) => d.open);
			toggleGroupsBtn.textContent = allOpen ? "Collapse All" : "Expand All";
			toggleGroupsBtn.addEventListener("click", () => {
				const nextOpen = !detailsList.every((d) => d.open);
				for (const d of detailsList) {
					d.open = nextOpen;
					if (d.dataset.assetGroup) {
						this.assetSectionOpenState[d.dataset.assetGroup] = nextOpen;
					}
				}
				toggleGroupsBtn.textContent = nextOpen ? "Collapse All" : "Expand All";
			});
		}
		const toggleReleasesBtn = document.getElementById("dl-toggle-all-releases");
		if (toggleReleasesBtn) {
			toggleReleasesBtn.addEventListener("click", () => {
				this.showAllReleases = !this.showAllReleases;
				this.renderMain();
			});
		}
		const toggleTagsBtn = document.getElementById("dl-toggle-all-tags");
		if (toggleTagsBtn) {
			toggleTagsBtn.addEventListener("click", () => {
				this.showAllTags = !this.showAllTags;
				this.renderMain();
			});
		}
		for (const btn of this.mainEl.querySelectorAll("[data-copy-sha]")) {
			btn.addEventListener("click", async () => {
				const sha = btn.dataset.copySha;
				if (!sha || !navigator.clipboard) {
					return;
				}
				try {
					await navigator.clipboard.writeText(sha);
					const prev = btn.textContent;
					btn.textContent = "Copied";
					setTimeout(() => { btn.textContent = prev; }, 1200);
				} catch {}
			});
		}
		for (const btn of this.mainEl.querySelectorAll("[data-copy-tag-link]")) {
			btn.addEventListener("click", async () => {
				const tag = btn.dataset.copyTagLink;
				if (!tag || !navigator.clipboard) {
					return;
				}
				const baseUrl = new URL("./", window.location.href).href.split("#")[0].split("?")[0];
				const url = `${baseUrl}#view=downloads&tag=${encodeURIComponent(tag)}`;
				try {
					await navigator.clipboard.writeText(url);
					const prevTitle = btn.title;
					btn.innerHTML = CHECK_ICON_SVG;
					btn.classList.add("is-copied");
					btn.title = "Copied";
					setTimeout(() => {
						btn.innerHTML = LINK_ICON_SVG;
						btn.classList.remove("is-copied");
						btn.title = prevTitle;
					}, 1200);
				} catch {}
			});
		}
	}
}
