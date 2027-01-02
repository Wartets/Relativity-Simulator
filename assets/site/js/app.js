import { discoverDocumentation, fetchTextFile, fetchJsonFile, hasCachedTextFile, prefetchTextFile } from "./docsLoader.js";
import { renderMarkdownDocument, hydrateDeferredMath, normalizePath, escapeHtml } from "./markdown.js";
import { highlightDocumentContent, clearDocumentHighlights, findBestHitIndex, searchDocuments } from "./docSearch.js";
import { DependenciesController } from "./dependenciesView.js";
import { MediaController } from "./mediaView.js";
import { AnalysisController } from "./analysisView.js";
import { DownloadsController } from "./downloadsView.js";
import { hydrateIcons, iconSvg } from "./icons.js";

const APP_PREFS_KEY = "site-app-state-v1";

const state = {
	activeView: "docs",
	currentDocPath: "README.md",
	currentSectionId: "",
	currentDocRaw: "",
	renderedDocPath: "",
	renderToken: 0,
	docsList: [],
	searchQuery: "",
	repoBaseUrl: "https://github.com/Wartets/Relativity-Simulator",
	repoBranch: "main",
	docSearchHits: [],
	docSearchIndex: -1,
	docSearchOptions: { caseSensitive: false, wholeWord: false, regex: false },
	globalSearchOptions: { caseSensitive: false, wholeWord: false, regex: false },
	globalSearchScope: "all",
	pendingSearchTarget: null,
	collapsedPanels: {
		"docs-left": false,
		"docs-right": false,
		"deps-left": false,
		"deps-right": false,
		"downloads-left": false
	},
	collapsedDocGroups: {
		"docs/testing/results": true,
		"docs/testing/results/performance": true,
		"docs/testing/suites": true
	},
	docScrollPositions: {},
	fulltextActive: false,
	fulltextToken: 0,
	lastDrawerTrigger: null
};

function saveAppState() {
	try {
		const payload = {
			activeView: state.activeView === "analysis" ? "docs" : state.activeView,
			currentDocPath: state.currentDocPath,
			currentSectionId: state.currentSectionId,
			searchQuery: state.searchQuery,
			collapsedPanels: state.collapsedPanels,
			collapsedDocGroups: state.collapsedDocGroups,
			docScrollPositions: state.docScrollPositions
		};
		localStorage.setItem(APP_PREFS_KEY, JSON.stringify(payload));
	} catch {}
}

function loadAppState() {
	try {
		const raw = localStorage.getItem(APP_PREFS_KEY);
		if (!raw) {
			return null;
		}
		const p = JSON.parse(raw);
		if (!p || typeof p !== "object") {
			return null;
		}
		if (typeof p.searchQuery === "string") {
			state.searchQuery = p.searchQuery;
		}
		if (p.collapsedPanels && typeof p.collapsedPanels === "object") {
			Object.assign(state.collapsedPanels, p.collapsedPanels);
		}
		if (p.collapsedDocGroups && typeof p.collapsedDocGroups === "object") {
			Object.assign(state.collapsedDocGroups, p.collapsedDocGroups);
		}
		if (p.docScrollPositions && typeof p.docScrollPositions === "object") {
			state.docScrollPositions = p.docScrollPositions;
		}
		return p;
	} catch {
		return null;
	}
}

const els = {
	githubRepoLink: document.getElementById("github-repo-link"),
	brandTitle: document.getElementById("brand-title"),
	versionBadge: document.getElementById("project-version-badge"),
	offlineBadge: document.getElementById("offline-badge"),
	swUpdateBtn: document.getElementById("sw-update-btn"),
	themeToggle: document.getElementById("theme-toggle"),
	sidebarToggle: document.getElementById("sidebar-toggle"),
	drawerBackdrop: document.getElementById("drawer-backdrop"),
	docTocToggle: document.getElementById("doc-toc-toggle"),
	depsInspectorToggle: document.getElementById("deps-inspector-toggle"),
	docsSearch: document.getElementById("docs-search"),
	docsModeFiles: document.getElementById("docs-mode-files"),
	docsModeFulltext: document.getElementById("docs-mode-fulltext"),
	docsOptCase: document.getElementById("docs-opt-case"),
	docsOptWord: document.getElementById("docs-opt-word"),
	docsOptRegex: document.getElementById("docs-opt-regex"),
	docsSearchScope: document.getElementById("docs-search-scope"),
	docsFulltextBtn: document.getElementById("docs-fulltext-btn"),
	depsSearch: document.getElementById("deps-search"),
	mediaSearch: document.getElementById("media-search"),
	navTabs: document.querySelectorAll(".nav-tab"),
	viewDocs: document.getElementById("view-docs"),
	viewMedia: document.getElementById("view-media"),
	viewDeps: document.getElementById("view-dependencies"),
	viewDownloads: document.getElementById("view-downloads"),
	viewAnalysis: document.getElementById("view-analysis"),
	docsSidebar: document.getElementById("docs-sidebar"),
	docsTocPanel: document.getElementById("docs-toc-panel"),
	depsSidebar: document.getElementById("deps-sidebar"),
	depsInspector: document.getElementById("deps-inspector"),
	downloadsSidebar: document.getElementById("downloads-sidebar"),
	downloadsMain: document.getElementById("downloads-main"),
	docsNavLoading: document.getElementById("docs-nav-loading"),
	docLoading: document.getElementById("doc-loading"),
	docsNavList: document.getElementById("docs-nav-list"),
	docBreadcrumb: document.getElementById("doc-breadcrumb"),
	docStats: document.getElementById("doc-stats"),
	docReadingProgress: document.getElementById("doc-reading-progress"),
	docReadingProgressBar: document.getElementById("doc-reading-progress-bar"),
	docCopyMarkdown: document.getElementById("doc-copy-markdown"),
	docDownloadMarkdown: document.getElementById("doc-download-markdown"),
	docPrint: document.getElementById("doc-print"),
	docCopyPermalink: document.getElementById("doc-copy-permalink"),
	docOpenGithub: document.getElementById("doc-open-github"),
	docContentSearch: document.getElementById("doc-content-search"),
	docOptCase: document.getElementById("doc-opt-case"),
	docOptWord: document.getElementById("doc-opt-word"),
	docOptRegex: document.getElementById("doc-opt-regex"),
	docContentSearchClear: document.getElementById("doc-content-search-clear"),
	docContentSearchControls: document.getElementById("doc-content-search-controls"),
	docContentSearchCount: document.getElementById("doc-content-search-count"),
	docContentSearchPrev: document.getElementById("doc-content-search-prev"),
	docContentSearchNext: document.getElementById("doc-content-search-next"),
	docMain: document.querySelector(".doc-main"),
	docContent: document.getElementById("doc-content"),
	docFooterNav: document.getElementById("doc-footer-nav"),
	docsTocList: document.getElementById("docs-toc-list"),
	mediaScrollArea: document.querySelector(".media-scroll-area"),
	backToTop: document.getElementById("back-to-top"),
	srLiveRegion: document.getElementById("sr-live-region")
};

function announce(message) {
	if (!els.srLiveRegion || !message) {
		return;
	}
	els.srLiveRegion.textContent = "";
	requestAnimationFrame(() => {
		if (els.srLiveRegion) {
			els.srLiveRegion.textContent = message;
		}
	});
}

const mediaController = new MediaController({
	onAnnounce: announce,
	onMediaChange: (mediaPath) => {
		if (state.activeView === "media") {
			const hash = mediaPath
				? `#view=media&media=${encodeURIComponent(mediaPath)}`
				: "#view=media";
			if (window.location.hash !== hash) {
				history.replaceState(null, "", hash);
			}
		}
	}
});

const depsController = new DependenciesController((selectedFile) => {
	if (state.activeView === "dependencies") {
		const hash = selectedFile
			? `#view=dependencies&file=${encodeURIComponent(selectedFile)}`
			: "#view=dependencies";
		if (window.location.hash !== hash) {
			history.replaceState(null, "", hash);
		}
	}
});

const analysisController = new AnalysisController({
	onOpenDoc: (docPath) => navigateToDoc(docPath, ""),
	onOpenDepFile: (filePath) => {
		window.location.hash = `#view=dependencies&file=${encodeURIComponent(filePath)}`;
	}
});

const downloadsController = new DownloadsController({
	onScroll: () => {
		updateBackToTopButton();
	},
	onTagChange: (tag) => {
		if (state.activeView === "downloads") {
			const hash = tag ? `#view=downloads&tag=${encodeURIComponent(tag)}` : "#view=downloads";
			if (window.location.hash !== hash) {
				history.replaceState(null, "", hash);
			}
		}
	}
});

function parseHash() {
	const raw = window.location.hash.replace(/^#/, "");
	if (raw && !raw.includes("=")) {
		return {
			view: "docs",
			doc: state.currentDocPath || "README.md",
			section: decodeURIComponent(raw),
			file: "",
			media: "",
			tag: ""
		};
	}
	const params = raw ? new URLSearchParams(raw) : new URLSearchParams(window.location.search);
	return {
		view: params.get("view") || "docs",
		doc: params.get("doc") ? normalizePath(params.get("doc")) : "README.md",
		section: params.get("section") || "",
		file: params.get("file") || "",
		media: params.get("media") ? normalizePath(params.get("media")) : "",
		tag: params.get("tag") || ""
	};
}

function closeAllDrawers(restoreFocus = false) {
	els.docsSidebar.classList.remove("is-open");
	els.docsTocPanel.classList.remove("is-open");
	els.depsSidebar.classList.remove("is-open");
	els.depsInspector.classList.remove("is-open");
	if (els.downloadsSidebar) {
		els.downloadsSidebar.classList.remove("is-open");
	}
	if (els.sidebarToggle) {
		els.sidebarToggle.setAttribute("aria-expanded", "false");
	}
	if (els.docTocToggle) {
		els.docTocToggle.setAttribute("aria-expanded", "false");
	}
	if (els.depsInspectorToggle) {
		els.depsInspectorToggle.setAttribute("aria-expanded", "false");
	}
	if (els.drawerBackdrop) {
		els.drawerBackdrop.hidden = true;
	}
	if (restoreFocus && state.lastDrawerTrigger && typeof state.lastDrawerTrigger.focus === "function") {
		state.lastDrawerTrigger.focus();
		state.lastDrawerTrigger = null;
	}
}

function toggleDrawer(panelEl, triggerEl = null) {
	if (!panelEl) {
		return;
	}
	const willOpen = !panelEl.classList.contains("is-open");
	closeAllDrawers(false);
	if (willOpen) {
		state.lastDrawerTrigger = triggerEl || document.activeElement;
		panelEl.classList.add("is-open");
		if (triggerEl) {
			triggerEl.setAttribute("aria-expanded", "true");
		}
		if (els.drawerBackdrop) {
			els.drawerBackdrop.hidden = false;
		}
		const closeBtn = panelEl.querySelector(".drawer-close-btn");
		if (closeBtn) {
			closeBtn.focus();
		}
	}
}

function setActiveView(viewName) {
	state.activeView = viewName;
	closeAllDrawers(false);
	for (const tab of els.navTabs) {
		const isActive = tab.dataset.view === viewName;
		tab.classList.toggle("is-active", isActive);
		tab.setAttribute("aria-selected", isActive ? "true" : "false");
		tab.setAttribute("tabindex", isActive ? "0" : "-1");
	}
	announce(`Switched to ${viewName} view`);
	els.viewDocs.hidden = viewName !== "docs";
	els.viewMedia.hidden = viewName !== "media";
	els.viewDeps.hidden = viewName !== "dependencies";
	if (els.viewDownloads) {
		els.viewDownloads.hidden = viewName !== "downloads";
	}
	if (els.viewAnalysis) {
		els.viewAnalysis.hidden = viewName !== "analysis";
	}

	if (els.sidebarToggle) {
		els.sidebarToggle.hidden = viewName === "media" || viewName === "analysis";
	}
	if (els.docReadingProgress) {
		els.docReadingProgress.hidden = viewName !== "docs";
	}

	if (viewName !== "media") {
		mediaController.suspendLightbox();
	}

	const baseSiteUrl = new URL("./", window.location.href).href.split("#")[0].split("?")[0];
	if (viewName === "media") {
		mediaController.load(state.docsList);
		updateSeoMetadata("Media Gallery - Relativity-Simulator", "Curved spacetime geodesic ray-tracing renders, accretion disk visualizations, and trajectory animations.", `${baseSiteUrl}?view=media`);
	} else if (viewName === "dependencies") {
		depsController.load().then(() => {
			depsController.renderer.resize();
		});
		updateSeoMetadata("Dependency Graph - Relativity-Simulator", "Interactive C++23, GLSL, and SPIR-V dependency explorer and codebase metrics for Relativity-Simulator.", `${baseSiteUrl}?view=dependencies`);
	} else if (viewName === "downloads") {
		downloadsController.load();
		updateSeoMetadata("Downloads & Releases - Relativity-Simulator", "Prebuilt Windows, Linux, and macOS binaries, runtime data archives, SHA-256 checksums, and SPDX SBOM for Relativity-Simulator.", `${baseSiteUrl}?view=downloads`);
	} else if (viewName === "analysis") {
		analysisController.load(state.docsList);
	}
	saveAppState();
	updateBackToTopPlacement();
	updateBackToTopButton();
}

function getActiveScrollContainer() {
	if (state.activeView === "docs") {
		return els.docMain;
	}
	if (state.activeView === "media") {
		return els.mediaScrollArea;
	}
	if (state.activeView === "downloads" && els.downloadsMain) {
		return els.downloadsMain;
	}
	if (state.activeView === "analysis" && els.viewAnalysis) {
		return els.viewAnalysis.querySelector(".analysis-scroll-area");
	}
	return null;
}

function syncSearchModeButtons() {
	if (els.docsModeFiles) {
		els.docsModeFiles.classList.toggle("is-active", !state.fulltextActive);
		els.docsModeFiles.setAttribute("aria-pressed", !state.fulltextActive ? "true" : "false");
	}
	if (els.docsModeFulltext) {
		els.docsModeFulltext.classList.toggle("is-active", state.fulltextActive);
		els.docsModeFulltext.setAttribute("aria-pressed", state.fulltextActive ? "true" : "false");
	}
	if (els.docsSearchScope) {
		els.docsSearchScope.hidden = !state.fulltextActive;
	}
	if (els.docsFulltextBtn) {
		els.docsFulltextBtn.hidden = state.fulltextActive || state.searchQuery.trim().length < 2;
	}
}

function syncOptionButtons(opts, caseBtn, wordBtn, regexBtn) {
	if (caseBtn) {
		caseBtn.classList.toggle("is-active", Boolean(opts.caseSensitive));
		caseBtn.setAttribute("aria-pressed", opts.caseSensitive ? "true" : "false");
	}
	if (wordBtn) {
		wordBtn.classList.toggle("is-active", Boolean(opts.wholeWord));
		wordBtn.setAttribute("aria-pressed", opts.wholeWord ? "true" : "false");
	}
	if (regexBtn) {
		regexBtn.classList.toggle("is-active", Boolean(opts.regex));
		regexBtn.setAttribute("aria-pressed", opts.regex ? "true" : "false");
	}
}

function renderDocsSidebar() {
	syncSearchModeButtons();
	if (state.fulltextActive && state.searchQuery.trim().length >= 1) {
		return 0;
	}
	const q = state.searchQuery.toLowerCase();
	const frag = document.createDocumentFragment();

	let currentGroupContainer = null;
	let lastGroup = null;
	let visibleCount = 0;

	for (const item of state.docsList) {
		if (q && !item.path.toLowerCase().includes(q) && !item.title.toLowerCase().includes(q)) {
			continue;
		}
		visibleCount += 1;
		if (item.group !== lastGroup) {
			lastGroup = item.group;
			const groupKey = item.group;
			const isCollapsed = !q && Boolean(state.collapsedDocGroups[groupKey]);

			const groupHeader = document.createElement("button");
			groupHeader.type = "button";
			groupHeader.className = "nav-group-toggle";
			groupHeader.setAttribute("aria-expanded", isCollapsed ? "false" : "true");

			const labelSpan = document.createElement("span");
			labelSpan.textContent = groupKey === "root" ? "Root" : groupKey;
			const chevSpan = document.createElement("span");
			chevSpan.className = "nav-group-chevron";
			chevSpan.setAttribute("aria-hidden", "true");
			chevSpan.textContent = isCollapsed ? "+" : "-";
			groupHeader.appendChild(labelSpan);
			groupHeader.appendChild(chevSpan);

			const groupItems = document.createElement("div");
			groupItems.className = "nav-group-items";
			groupItems.hidden = isCollapsed;

			groupHeader.addEventListener("click", () => {
				const nextCollapsed = !groupItems.hidden;
				groupItems.hidden = nextCollapsed;
				groupHeader.setAttribute("aria-expanded", nextCollapsed ? "false" : "true");
				chevSpan.textContent = nextCollapsed ? "+" : "-";
				state.collapsedDocGroups[groupKey] = nextCollapsed;
				saveAppState();
			});

			frag.appendChild(groupHeader);
			frag.appendChild(groupItems);
			currentGroupContainer = groupItems;
		}
		const btn = document.createElement("button");
		btn.type = "button";
		btn.className = "nav-item";
		if (item.path === state.currentDocPath) {
			btn.classList.add("is-active");
			btn.setAttribute("aria-current", "page");
		}
		btn.textContent = item.title;
		btn.title = item.path;
		btn.addEventListener("click", () => {
			navigateToDoc(item.path, "");
			closeAllDrawers(false);
		});
		currentGroupContainer.appendChild(btn);
	}
	els.docsNavList.replaceChildren(frag);
	return visibleCount;
}

function renderDocFooterNav() {
	if (!els.docFooterNav) {
		return;
	}
	const list = state.docsList || [];
	const idx = list.findIndex((item) => item.path === state.currentDocPath);
	if (idx === -1 || list.length <= 1) {
		els.docFooterNav.hidden = true;
		els.docFooterNav.replaceChildren();
		return;
	}

	const prevDoc = idx > 0 ? list[idx - 1] : null;
	const nextDoc = idx < list.length - 1 ? list[idx + 1] : null;
	const frag = document.createDocumentFragment();

	if (prevDoc) {
		const prevLink = document.createElement("a");
		prevLink.className = "doc-pager-btn doc-pager-prev";
		prevLink.href = `#doc=${encodeURIComponent(prevDoc.path)}`;
		prevLink.innerHTML = `<span class="doc-pager-dir">Previous</span><span class="doc-pager-title">${escapeHtml(prevDoc.title)}</span>`;
		prevLink.addEventListener("click", (e) => {
			e.preventDefault();
			navigateToDoc(prevDoc.path, "");
		});
		frag.appendChild(prevLink);
	} else {
		frag.appendChild(document.createElement("span"));
	}

	if (nextDoc) {
		const nextLink = document.createElement("a");
		nextLink.className = "doc-pager-btn doc-pager-next";
		nextLink.href = `#doc=${encodeURIComponent(nextDoc.path)}`;
		nextLink.innerHTML = `<span class="doc-pager-dir">Next</span><span class="doc-pager-title">${escapeHtml(nextDoc.title)}</span>`;
		nextLink.addEventListener("click", (e) => {
			e.preventDefault();
			navigateToDoc(nextDoc.path, "");
		});
		frag.appendChild(nextLink);
	}

	els.docFooterNav.replaceChildren(frag);
	els.docFooterNav.hidden = false;
}

function renderBreadcrumb(docPath) {
	if (!els.docBreadcrumb) {
		return;
	}
	const parts = String(docPath || "").split("/").filter(Boolean);
	const frag = document.createDocumentFragment();
	for (let i = 0; i < parts.length; i += 1) {
		if (i > 0) {
			const sep = document.createElement("span");
			sep.className = "doc-breadcrumb-sep";
			sep.textContent = "/";
			frag.appendChild(sep);
		}
		const isLast = i === parts.length - 1;
		const segmentPath = parts.slice(0, i + 1).join("/");
		const btn = document.createElement("button");
		btn.type = "button";
		btn.className = `doc-breadcrumb-segment${isLast ? " is-current" : ""}`;
		btn.textContent = parts[i];
		btn.title = segmentPath;
		btn.addEventListener("click", () => {
			if (isLast) {
				navigateToDoc(docPath, "");
				return;
			}
			const candidateReadme = `${segmentPath}/README.md`;
			const candidateIndex = `${segmentPath}/INDEX.md`;
			const match = state.docsList.find((d) => d.path === candidateReadme || d.path === candidateIndex);
			if (match) {
				navigateToDoc(match.path, "");
			} else if (els.docsSearch) {
				els.docsSearch.value = `${segmentPath}/`;
				state.searchQuery = els.docsSearch.value;
				saveAppState();
				renderDocsSidebar();
				if (window.innerWidth <= 820) {
					toggleDrawer(els.docsSidebar, els.sidebarToggle);
				}
			}
		});
		frag.appendChild(btn);
	}
	els.docBreadcrumb.replaceChildren(frag);
}

function updateDocGithubLink(docPath) {
	if (!els.docOpenGithub) {
		return;
	}
	const encodedPath = String(docPath || "").split("/").map(encodeURIComponent).join("/");
	els.docOpenGithub.href = `${state.repoBaseUrl}/blob/${encodeURIComponent(state.repoBranch)}/${encodedPath}`;
}

function clearDocContentSearch() {
	clearDocumentHighlights(els.docContent);
	state.docSearchHits = [];
	state.docSearchIndex = -1;
	if (els.docContentSearchControls) {
		els.docContentSearchControls.hidden = true;
	}
	if (els.docContentSearchCount) {
		els.docContentSearchCount.textContent = "0 / 0";
		els.docContentSearchCount.classList.remove("is-error");
	}
	if (els.docContentSearchClear) {
		els.docContentSearchClear.hidden = !(els.docContentSearch && els.docContentSearch.value.trim());
	}
}

function focusDocSearchMatch(index) {
	const total = state.docSearchHits.length;
	if (total === 0) {
		if (els.docContentSearchCount) {
			els.docContentSearchCount.textContent = "0 / 0";
		}
		return;
	}
	const next = ((index % total) + total) % total;
	for (let i = 0; i < total; i += 1) {
		const isCur = i === next;
		for (const mark of state.docSearchHits[i].marks) {
			mark.classList.toggle("is-current", isCur);
		}
	}
	state.docSearchIndex = next;
	if (els.docContentSearchCount) {
		els.docContentSearchCount.textContent = `${next + 1} / ${total}`;
	}
	const firstMark = state.docSearchHits[next].marks[0];
	if (firstMark) {
		let parentDetails = firstMark.closest("details");
		while (parentDetails) {
			parentDetails.open = true;
			parentDetails = parentDetails.parentElement ? parentDetails.parentElement.closest("details") : null;
		}
		firstMark.scrollIntoView({ behavior: "auto", block: "center" });
		requestAnimationFrame(() => {
			updateTocScrollspy();
			updateReadingProgress();
			updateBackToTopButton();
		});
	}
}

function runDocContentSearch(query, preferredTarget = null) {
	clearDocContentSearch();
	const trimmed = String(query || "").trim();
	if (els.docContentSearchClear) {
		els.docContentSearchClear.hidden = !trimmed;
	}
	if (!trimmed || !els.docContent) {
		return false;
	}

	const res = highlightDocumentContent(els.docContent, trimmed, state.docSearchOptions);
	if (els.docContentSearchControls) {
		els.docContentSearchControls.hidden = false;
	}
	if (!res.valid) {
		if (els.docContentSearchCount) {
			els.docContentSearchCount.textContent = "Invalid regex";
			els.docContentSearchCount.classList.add("is-error");
		}
		announce("Invalid search regular expression");
		return false;
	}

	state.docSearchHits = res.hits;
	if (state.docSearchHits.length > 0) {
		const targetIdx = preferredTarget ? findBestHitIndex(state.docSearchHits, preferredTarget) : 0;
		focusDocSearchMatch(targetIdx);
		announce(`${state.docSearchHits.length} matches found in document`);
		return true;
	}
	if (els.docContentSearchCount) {
		els.docContentSearchCount.textContent = "0 / 0";
	}
	announce("No matches found in document");
	return false;
}

function updateTocScrollspy() {
	if (!els.docMain || !els.docContent || !els.docsTocList || state.activeView !== "docs") {
		return;
	}
	const tocItems = els.docsTocList.querySelectorAll(".toc-item");
	if (tocItems.length === 0) {
		return;
	}
	const headings = els.docContent.querySelectorAll("h1[id], h2[id], h3[id], h4[id]");
	if (headings.length === 0) {
		return;
	}
	const scrollTop = els.docMain.scrollTop;
	const atTop = scrollTop <= 8;
	const atBottom = scrollTop + els.docMain.clientHeight >= els.docMain.scrollHeight - 4;
	let activeId = headings[0].id;
	if (atTop) {
		activeId = headings[0].id;
	} else if (atBottom) {
		activeId = headings[headings.length - 1].id;
	} else {
		const mainTop = els.docMain.getBoundingClientRect().top;
		for (const h of headings) {
			if (h.getBoundingClientRect().top - mainTop <= 72) {
				activeId = h.id;
			}
		}
	}
	let activeItem = null;
	let activeIndex = -1;
	for (let i = 0; i < tocItems.length; i += 1) {
		const item = tocItems[i];
		const isActive = item.dataset.section === activeId;
		item.classList.toggle("is-active", isActive);
		if (isActive) {
			item.setAttribute("aria-current", "true");
			activeItem = item;
			activeIndex = i;
		} else {
			item.removeAttribute("aria-current");
		}
	}
	if (!els.docsTocList || !activeItem) {
		return;
	}
	if (atTop || activeIndex === 0) {
		els.docsTocList.scrollTop = 0;
		return;
	}
	const listRect = els.docsTocList.getBoundingClientRect();
	const itemRect = activeItem.getBoundingClientRect();
	const minVisibleTop = listRect.top + 4;
	const maxVisibleBottom = listRect.bottom - 4;
	if (itemRect.top < minVisibleTop) {
		els.docsTocList.scrollTop -= (minVisibleTop - itemRect.top);
	} else if (itemRect.bottom > maxVisibleBottom) {
		els.docsTocList.scrollTop += (itemRect.bottom - maxVisibleBottom);
	}
}

function renderToc(tocItems) {
	const frag = document.createDocumentFragment();
	for (const item of tocItems) {
		const btn = document.createElement("button");
		btn.type = "button";
		btn.className = `toc-item toc-h${item.level}`;
		btn.dataset.section = item.id;
		btn.textContent = item.text;
		btn.addEventListener("click", () => {
			navigateToDoc(state.currentDocPath, item.id);
			closeAllDrawers();
		});
		frag.appendChild(btn);
	}
	els.docsTocList.replaceChildren(frag);
	updateTocScrollspy();
}

function findSectionElement(sectionId) {
	if (!sectionId) {
		return null;
	}
	const decoded = decodeURIComponent(sectionId).replace(/^#/, "");
	const direct = document.getElementById(decoded);
	if (direct) {
		return direct;
	}
	const lower = decoded.toLowerCase();
	const headings = els.docContent.querySelectorAll("[id]");
	for (const el of headings) {
		if (el.id.toLowerCase() === lower) {
			return el;
		}
	}
	return null;
}

function scrollToDocSection(sectionId) {
	if (sectionId) {
		const target = findSectionElement(sectionId);
		if (target) {
			target.scrollIntoView({ behavior: "auto", block: "start" });
			requestAnimationFrame(() => {
				const retry = findSectionElement(sectionId);
				if (retry) {
					retry.scrollIntoView({ behavior: "auto", block: "start" });
				}
				updateBackToTopButton();
			});
		}
		return;
	}
	if (els.docMain) {
		els.docMain.scrollTop = 0;
	}
	if (els.docsTocList) {
		els.docsTocList.scrollTop = 0;
	}
	updateTocScrollspy();
	updateBackToTopButton();
}

let backToTopBaseBottom = 18;

function updateBackToTopPlacement() {
	if (!els.backToTop) {
		return;
	}
	const container = getActiveScrollContainer();
	if (!container) {
		return;
	}
	const rect = container.getBoundingClientRect();
	if (rect.width <= 0 || rect.height <= 0) {
		return;
	}
	const rightOffset = Math.max(16, Math.round(window.innerWidth - rect.right + 18));
	backToTopBaseBottom = Math.max(18, Math.round(window.innerHeight - rect.bottom + 18));
	els.backToTop.style.right = `${rightOffset}px`;
	els.backToTop.style.bottom = `${backToTopBaseBottom}px`;
}

function getActiveFooterElement() {
	if (state.activeView === "docs") {
		return els.docFooterNav;
	}
	if (state.activeView === "media") {
		return document.getElementById("media-pagination");
	}
	return null;
}

function updateReadingProgress() {
	if (!els.docReadingProgressBar || !els.docMain) {
		return;
	}
	const maxScroll = els.docMain.scrollHeight - els.docMain.clientHeight;
	const pct = maxScroll > 0 ? Math.min(100, Math.max(0, (els.docMain.scrollTop / maxScroll) * 100)) : 0;
	els.docReadingProgressBar.style.width = `${pct.toFixed(1)}%`;
}

function updateDocStats(stats) {
	if (!els.docStats) {
		return;
	}
	if (!stats) {
		els.docStats.textContent = "";
		return;
	}
	els.docStats.textContent = `${stats.readingMinutes} min read | ${stats.wordCount} words | ${stats.equationCount} equations`;
}

function updateBackToTopButton() {
	if (!els.backToTop) {
		return;
	}
	const container = getActiveScrollContainer();
	const shouldShow = Boolean(container && container.scrollTop > 220);
	els.backToTop.classList.toggle("is-visible", shouldShow);
	if (!shouldShow) {
		els.backToTop.style.bottom = `${backToTopBaseBottom}px`;
		return;
	}
	let bottomPx = backToTopBaseBottom;
	const footerEl = getActiveFooterElement();
	if (footerEl && !footerEl.hidden && container) {
		const containerRect = container.getBoundingClientRect();
		const footerRect = footerEl.getBoundingClientRect();
		const visibleBottom = Math.min(window.innerHeight, containerRect.bottom);
		if (footerRect.height > 0 && footerRect.top < visibleBottom) {
			bottomPx = Math.max(backToTopBaseBottom, Math.round(window.innerHeight - footerRect.top + 12));
		}
	}
	els.backToTop.style.bottom = `${bottomPx}px`;
}

async function openDocument(docPath, sectionId = "") {
	const cleanPath = normalizePath(docPath || "README.md");
	state.currentDocPath = cleanPath;
	state.currentSectionId = sectionId || "";
	saveAppState();
	renderDocsSidebar();
	renderBreadcrumb(cleanPath);
	updateDocGithubLink(cleanPath);

	if (cleanPath === state.renderedDocPath && els.docContent.innerHTML !== "") {
		if (els.docLoading) {
			els.docLoading.hidden = true;
		}
		const target = state.pendingSearchTarget;
		state.pendingSearchTarget = null;
		if (target && els.docContentSearch && els.docContentSearch.value.trim()) {
			if (!runDocContentSearch(els.docContentSearch.value, target)) {
				scrollToDocSection(sectionId);
			}
		} else {
			scrollToDocSection(sectionId);
		}
		renderDocFooterNav();
		return;
	}

	const currentToken = ++state.renderToken;
	const alreadyCached = hasCachedTextFile(cleanPath);
	let showDelayTimer = null;
	let maxTimeoutTimer = null;

	const docLoadStart = performance.now();
	const slowDocTimer = setTimeout(() => {
		console.error(`[app] Document ${cleanPath} is taking more than 30s to load.`);
	}, 30000);

	if (els.docLoading) {
		els.docLoading.hidden = true;
		if (!alreadyCached) {
			showDelayTimer = setTimeout(() => {
				if (currentToken === state.renderToken && els.docLoading) {
					els.docLoading.hidden = false;
				}
			}, 160);
		}
		maxTimeoutTimer = setTimeout(() => {
			if (currentToken === state.renderToken && els.docLoading) {
				els.docLoading.hidden = true;
				console.warn(`[app] Document loading indicator timed out for ${cleanPath}.`);
			}
		}, 10000);
	}

	try {
		const raw = await fetchTextFile(cleanPath, 10000);
		const docElapsed = Math.round(performance.now() - docLoadStart);
		if (docElapsed >= 30000) {
			console.error(`[app] Document ${cleanPath} took ${docElapsed}ms (>30s) to load.`);
		}
		if (currentToken !== state.renderToken) {
			return;
		}
		if (showDelayTimer !== null) {
			clearTimeout(showDelayTimer);
			showDelayTimer = null;
		}
		if (els.docLoading) {
			els.docLoading.hidden = true;
		}
		state.currentDocRaw = raw;
		const { html, toc, tokens, stats } = renderMarkdownDocument(raw, cleanPath, state.repoBaseUrl);
		els.docContent.innerHTML = html;
		state.renderedDocPath = cleanPath;
		updateDocStats(stats);
		renderToc(toc);
		renderDocFooterNav();
		normalizeWideTables();
		scheduleAdjacentDocPrefetch(cleanPath);
		const baseSiteUrl = new URL("./", window.location.href).href.split("#")[0].split("?")[0];
		const h1El = els.docContent.querySelector("h1");
		const docTitle = h1El ? h1El.textContent.replace(/#$/, "").trim() : cleanPath;
		const firstPara = els.docContent.querySelector("p");
		const rawExcerpt = firstPara ? firstPara.textContent.replace(/\s+/g, " ").trim() : "";
		const docDesc = rawExcerpt.length > 160 ? `${rawExcerpt.slice(0, 157)}...` : (rawExcerpt || `${docTitle} — Relativity-Simulator technical documentation.`);
		const canonicalUrl = cleanPath === "README.md" ? baseSiteUrl : `${baseSiteUrl}?doc=${encodeURIComponent(cleanPath)}`;
		const fullTitle = cleanPath === "README.md" ? `${docTitle} — General Relativity Simulation & Ray-Tracing Engine` : `${docTitle} — Relativity-Simulator`;
		updateSeoMetadata(fullTitle, docDesc, canonicalUrl);
		announce(`Loaded document ${cleanPath}`);

		if (tokens && tokens.length > 250) {
			hydrateDeferredMath(els.docContent, tokens, () => currentToken !== state.renderToken);
		}

		const wrapButtons = els.docContent.querySelectorAll(".code-wrap-btn");
		for (const btn of wrapButtons) {
			btn.addEventListener("click", () => {
				const wrap = btn.closest(".code-block-wrap");
				if (!wrap) {
					return;
				}
				const isWrapped = wrap.classList.toggle("is-wrapped");
				btn.classList.toggle("is-active", isWrapped);
				btn.setAttribute("aria-pressed", isWrapped ? "true" : "false");
				btn.textContent = isWrapped ? "Scroll" : "Wrap";
			});
		}

		const copyButtons = els.docContent.querySelectorAll(".code-copy-btn");
		for (const btn of copyButtons) {
			btn.addEventListener("click", async () => {
				const wrap = btn.closest(".code-block-wrap");
				const codeEl = wrap ? wrap.querySelector("pre code") || wrap.querySelector("pre") : null;
				if (!codeEl || !navigator.clipboard) {
					return;
				}
				try {
					await navigator.clipboard.writeText(codeEl.textContent || "");
					btn.textContent = "Copied";
					announce("Code copied to clipboard");
					setTimeout(() => { btn.textContent = "Copy"; }, 1200);
				} catch {}
			});
		}

		const pendingTarget = state.pendingSearchTarget;
		state.pendingSearchTarget = null;
		let focusedSearchMatch = false;
		if (els.docContentSearch && els.docContentSearch.value.trim()) {
			focusedSearchMatch = runDocContentSearch(els.docContentSearch.value, pendingTarget);
		} else {
			clearDocContentSearch();
		}

		const links = els.docContent.querySelectorAll("a");
		for (const link of links) {
			if (link.classList.contains("heading-anchor")) {
				link.addEventListener("click", (e) => {
					e.preventDefault();
					const sec = link.dataset.section || "";
					const hash = `#doc=${encodeURIComponent(cleanPath)}${sec ? `&section=${encodeURIComponent(sec)}` : ""}`;
					if (window.location.hash !== hash) {
						history.replaceState(null, "", hash);
					}
				});
			} else if (link.dataset.docPath) {
				link.addEventListener("click", (e) => {
					e.preventDefault();
					navigateToDoc(link.dataset.docPath, link.dataset.section || "");
				});
			} else if (link.dataset.section) {
				link.addEventListener("click", (e) => {
					e.preventDefault();
					navigateToDoc(cleanPath, link.dataset.section);
				});
			} else if (link.dataset.internalHash) {
				link.addEventListener("click", (e) => {
					e.preventDefault();
					const targetHash = link.dataset.internalHash;
					if (window.location.hash === targetHash) {
						handleRoute();
					} else {
						window.location.hash = targetHash;
					}
				});
			}
		}

		const docImages = els.docContent.querySelectorAll("img");
		if (docImages.length > 0) {
			mediaController.ensureRepoInfo().catch(() => {});
		}
		for (const img of docImages) {
			img.addEventListener("error", async () => {
				const rawSrc = img.getAttribute("src") || "";
				if (!rawSrc || /^(?:https?:|data:)/i.test(rawSrc)) {
					return;
				}
				await mediaController.ensureRepoInfo();
				const urls = mediaController.resolveLfsFallbackUrls(rawSrc);
				const idx = Number(img.dataset.lfsRetryIndex || 0);
				if (idx < urls.length) {
					img.dataset.lfsRetryIndex = String(idx + 1);
					const lfsUrl = urls[idx];
					if (lfsUrl && img.src !== lfsUrl) {
						img.src = lfsUrl;
						return;
					}
				}
				const netRetries = Number(img.dataset.netRetryCount || 0);
				if (netRetries < 2) {
					img.dataset.netRetryCount = String(netRetries + 1);
					const base = urls[0] || rawSrc;
					const sep = base.includes("?") ? "&" : "?";
					setTimeout(() => {
						img.src = `${base}${sep}_r=${netRetries + 1}`;
					}, 600 * (netRetries + 1));
				}
			});
			if (img.classList.contains("md-badge")) {
				img.addEventListener("error", () => {
					const fallback = document.createElement("span");
					fallback.className = "md-badge-fallback";
					fallback.textContent = img.getAttribute("alt") || "Status";
					img.replaceWith(fallback);
				}, { once: true });
			} else if (!img.closest("a")) {
				img.addEventListener("click", () => {
					const src = img.getAttribute("src");
					if (src) {
						mediaController.openSingleImage(img.currentSrc || src, img.getAttribute("alt") || "");
					}
				});
			}
		}

		const docVideos = els.docContent.querySelectorAll("video");
		for (const video of docVideos) {
			video.addEventListener("error", async () => {
				const rawSrc = video.getAttribute("src") || "";
				if (!rawSrc || /^(?:https?:|data:)/i.test(rawSrc)) {
					return;
				}
				await mediaController.ensureRepoInfo();
				const urls = mediaController.resolveLfsFallbackUrls(rawSrc);
				const idx = Number(video.dataset.lfsRetryIndex || 0);
				if (idx >= urls.length) {
					return;
				}
				video.dataset.lfsRetryIndex = String(idx + 1);
				const lfsUrl = urls[idx];
				if (lfsUrl && video.src !== lfsUrl) {
					video.src = lfsUrl;
				}
			});
		}

		if (focusedSearchMatch) {
			updateTocScrollspy();
			updateBackToTopButton();
		} else if (sectionId) {
			scrollToDocSection(sectionId);
		} else if (els.docMain && Number.isFinite(state.docScrollPositions[cleanPath])) {
			els.docMain.scrollTop = state.docScrollPositions[cleanPath];
			updateBackToTopButton();
		} else {
			scrollToDocSection("");
		}
		updateReadingProgress();
	} catch (err) {
		state.currentDocRaw = "";
		state.renderedDocPath = "";
		updateDocStats(null);
		updateReadingProgress();
		const netStatus = navigator.onLine ? "Online" : "Offline";
		const checkedAt = new Date().toISOString().slice(0, 19).replace("T", " ");
		els.docContent.innerHTML = `<div class="load-error-panel"><div class="load-error-title">Unable to load <code>${escapeHtml(cleanPath)}</code></div><div class="load-error-details">Error: ${escapeHtml(err.message)}<br>Network: ${netStatus} | Time: ${checkedAt} UTC</div><div class="load-error-actions"><button type="button" id="doc-retry-btn" class="btn-secondary btn-sm">Retry</button><button type="button" id="doc-fallback-readme" class="btn-secondary btn-sm">Open README.md</button></div></div>`;
		const retryBtn = document.getElementById("doc-retry-btn");
		if (retryBtn) {
			retryBtn.addEventListener("click", () => {
				openDocument(cleanPath, sectionId);
			});
		}
		const fallbackBtn = document.getElementById("doc-fallback-readme");
		if (fallbackBtn) {
			fallbackBtn.addEventListener("click", () => {
				navigateToDoc("README.md", "");
			});
		}
		els.docsTocList.innerHTML = "";
		renderDocFooterNav();
		console.warn(`[app] Failed to load document ${cleanPath}:`, err);
	} finally {
		clearTimeout(slowDocTimer);
		if (showDelayTimer !== null) {
			clearTimeout(showDelayTimer);
		}
		if (maxTimeoutTimer !== null) {
			clearTimeout(maxTimeoutTimer);
		}
		if (els.docLoading) {
			els.docLoading.hidden = true;
		}
	}
}

async function runGlobalDocsSearch(rawQuery) {
	const query = String(rawQuery || "").trim();
	if (!query) {
		renderDocsSidebar();
		return;
	}
	const token = ++state.fulltextToken;
	state.fulltextActive = true;
	syncSearchModeButtons();
	if (els.docsNavLoading) {
		els.docsNavLoading.hidden = false;
	}

	const searchRes = await searchDocuments(
		state.docsList || [],
		(p) => fetchTextFile(p, 8000),
		query,
		state.globalSearchOptions,
		{ mode: state.globalSearchScope, currentDocPath: state.currentDocPath }
	);

	if (token !== state.fulltextToken) {
		return;
	}
	if (els.docsNavLoading) {
		els.docsNavLoading.hidden = true;
	}

	const frag = document.createDocumentFragment();
	const header = document.createElement("div");
	header.className = "fulltext-header";
	header.innerHTML = searchRes.valid
		? `<span>${searchRes.totalHits} match${searchRes.totalHits === 1 ? "" : "es"} in ${searchRes.totalDocs} doc${searchRes.totalDocs === 1 ? "" : "s"}</span>`
		: `<span class="toc-search-count is-error">${escapeHtml(searchRes.error)}</span>`;
	const backBtn = document.createElement("button");
	backBtn.type = "button";
	backBtn.className = "btn-secondary btn-sm";
	backBtn.textContent = "Files";
	backBtn.addEventListener("click", () => {
		state.fulltextActive = false;
		renderDocsSidebar();
	});
	header.appendChild(backBtn);
	frag.appendChild(header);

	if (!searchRes.valid) {
		els.docsNavList.replaceChildren(frag);
		return;
	}

	if (searchRes.groups.length === 0) {
		const empty = document.createElement("div");
		empty.className = "inspector-body";
		empty.textContent = `No matches for "${query}".`;
		frag.appendChild(empty);
	} else {
		for (const group of searchRes.groups) {
			const wrap = document.createElement("div");
			wrap.className = "fulltext-doc-group";
			const titleRow = document.createElement("div");
			titleRow.className = "fulltext-doc-title";
			const countLabel = group.totalDocHits && group.totalDocHits > group.hits.length
				? `${group.hits.length}/${group.totalDocHits}`
				: String(group.totalDocHits || group.hits.length);
			titleRow.innerHTML = `<span>${escapeHtml(group.doc.title)}</span><span class="tree-meta">${countLabel}</span>`;
			wrap.appendChild(titleRow);

			for (const hit of group.hits) {
				const btn = document.createElement("button");
				btn.type = "button";
				btn.className = "fulltext-hit-btn";
				const locLabel = hit.sectionText ? `${hit.sectionText} (L${hit.line})` : `Line ${hit.line}`;
				const kindBadge = hit.kind !== "body" ? `<span class="fulltext-hit-badge">${escapeHtml(hit.kind)}</span>` : "";
				btn.innerHTML = `<span class="fulltext-hit-meta"><span class="fulltext-hit-section">${escapeHtml(locLabel)}</span>${kindBadge}</span><span class="fulltext-hit-snippet">${hit.snippetHtml}</span>`;
				btn.addEventListener("click", () => {
					state.docSearchOptions = { ...state.globalSearchOptions };
					syncOptionButtons(state.docSearchOptions, els.docOptCase, els.docOptWord, els.docOptRegex);
					if (els.docContentSearch) {
						els.docContentSearch.value = query;
					}
					const targetInfo = {
						sectionSlug: hit.sectionSlug,
						occurrenceInSection: hit.occurrenceInSection,
						snippetText: hit.plainText
					};
					navigateToDoc(group.doc.path, hit.sectionSlug, query, targetInfo);
					closeAllDrawers(false);
				});
				wrap.appendChild(btn);
			}
			frag.appendChild(wrap);
		}
	}

	els.docsNavList.replaceChildren(frag);
	announce(`Found ${searchRes.totalHits} matches across ${searchRes.totalDocs} documents`);
}

function navigateToDoc(docPath, sectionId = "", highlightQuery = "", searchTarget = null) {
	const cleanPath = normalizePath(docPath || "README.md");
	const hash = `#doc=${encodeURIComponent(cleanPath)}${sectionId ? `&section=${encodeURIComponent(sectionId)}` : ""}`;
	state.pendingSearchTarget = searchTarget || null;
	if (state.activeView !== "docs") {
		setActiveView("docs");
	}
	if (cleanPath === state.renderedDocPath && els.docContent.innerHTML !== "") {
		state.currentDocPath = cleanPath;
		state.currentSectionId = sectionId || "";
		saveAppState();
		if (window.location.hash !== hash) {
			history.replaceState(null, "", hash);
		}
		if (highlightQuery) {
			const matched = runDocContentSearch(highlightQuery, state.pendingSearchTarget);
			state.pendingSearchTarget = null;
			if (!matched) {
				scrollToDocSection(sectionId);
			}
		} else {
			state.pendingSearchTarget = null;
			scrollToDocSection(sectionId);
		}
		return;
	}
	if (window.location.hash === hash) {
		openDocument(cleanPath, sectionId);
	} else {
		window.location.hash = hash;
	}
}

async function loadMetadataHeader() {
	const readmeEntry = state.docsList.find((d) => d.path === "README.md");
	let siteTitle = (readmeEntry && readmeEntry.title) ? readmeEntry.title : "Relativity-Simulator";
	try {
		const json = await fetchJsonFile("docs/dependencies.json");
		if (json && json.metadata) {
			if (json.metadata.projectVersion) {
				els.versionBadge.textContent = `v${json.metadata.projectVersion}`;
				els.versionBadge.hidden = false;
				const ldScript = document.querySelector('script[type="application/ld+json"]');
				if (ldScript) {
					try {
						const ldData = JSON.parse(ldScript.textContent);
						if (ldData && Array.isArray(ldData["@graph"])) {
							for (const node of ldData["@graph"]) {
								if (node && node["@type"] === "SoftwareApplication") {
									node.softwareVersion = String(json.metadata.projectVersion);
								}
							}
							ldScript.textContent = JSON.stringify(ldData);
						}
					} catch {}
				}
			}
			if (json.metadata.git && json.metadata.git.remoteUrl) {
				const m = String(json.metadata.git.remoteUrl).match(/github\.com[:/]([^/]+)\/([^/.\s]+)/i);
				if (m) {
					const repoName = m[2].replace(/\.git$/i, "");
					state.repoBaseUrl = `https://github.com/${m[1]}/${repoName}`;
					if (els.githubRepoLink) {
						els.githubRepoLink.href = state.repoBaseUrl;
					}
					if (!readmeEntry && repoName) {
						siteTitle = repoName;
					}
				}
			}
			if (json.metadata.git && json.metadata.git.branch && json.metadata.git.branch !== "HEAD") {
				state.repoBranch = json.metadata.git.branch;
			}
			updateDocGithubLink(state.currentDocPath);
		}
	} catch {}
	els.brandTitle.textContent = siteTitle;
	document.title = siteTitle;
}

function updateSeoMetadata(title, description, canonicalUrl) {
	if (title) {
		document.title = title;
	}
	const setMeta = (selector, attr, value) => {
		const el = document.querySelector(selector);
		if (el && value) {
			el.setAttribute(attr, value);
		}
	};
	setMeta('meta[name="description"]', "content", description);
	setMeta('meta[property="og:title"]', "content", title);
	setMeta('meta[property="og:description"]', "content", description);
	setMeta('meta[property="og:url"]', "content", canonicalUrl);
	setMeta('meta[name="twitter:title"]', "content", title);
	setMeta('meta[name="twitter:description"]', "content", description);
	setMeta('meta[name="twitter:url"]', "content", canonicalUrl);
	setMeta('link[rel="canonical"]', "href", canonicalUrl);
}

async function handleRoute() {
	const hasExplicitHash = (window.location.hash && window.location.hash.length > 1) || (window.location.search && window.location.search.length > 1);
	const route = parseHash();
	if (!hasExplicitHash) {
		const saved = loadAppState();
		if (saved) {
			if (saved.activeView === "dependencies") {
				route.view = "dependencies";
			} else if (saved.activeView === "media") {
				route.view = "media";
			} else if (saved.activeView === "downloads") {
				route.view = "downloads";
			} else if (saved.currentDocPath) {
				route.view = "docs";
				route.doc = saved.currentDocPath;
				route.section = saved.currentSectionId || "";
			}
		}
	}
	if (route.view === "dependencies") {
		setActiveView("dependencies");
		await depsController.load();
		if (route.file) {
			depsController.selectFile(route.file);
		} else {
			depsController.resetToInitialView();
		}
	} else if (route.view === "media") {
		setActiveView("media");
		if (route.media) {
			mediaController.load(state.docsList).then(() => {
				mediaController.openMediaByPath(route.media);
			});
		} else {
			mediaController.resetToInitialView();
		}
	} else if (route.view === "downloads") {
		setActiveView("downloads");
		downloadsController.load(false, route.tag);
	} else if (route.view === "analysis") {
		setActiveView("analysis");
	} else {
		setActiveView("docs");
		await openDocument(route.doc, route.section);
	}
}

function normalizeWideTables() {
	if (!els.docContent) {
		return;
	}
	const tables = els.docContent.querySelectorAll("table");
	for (const table of tables) {
		const firstRow = table.rows && table.rows[0];
		const colCount = firstRow ? firstRow.cells.length : 0;
		const wrap = table.closest(".table-scroll-wrap");
		const availableWidth = wrap ? wrap.clientWidth : els.docContent.clientWidth;
		const isWide = colCount >= 4 || table.scrollWidth > availableWidth;
		table.classList.toggle("is-wide-table", isWide);
	}
}

function scheduleAdjacentDocPrefetch(currentPath) {
	const list = state.docsList || [];
	const idx = list.findIndex((item) => item.path === currentPath);
	if (idx === -1) {
		return;
	}
	const targets = [];
	if (idx > 0) { targets.push(list[idx - 1].path); }
	if (idx < list.length - 1) { targets.push(list[idx + 1].path); }
	const runPrefetch = () => {
		for (const p of targets) {
			prefetchTextFile(p);
		}
	};
	if (typeof window.requestIdleCallback === "function") {
		window.requestIdleCallback(runPrefetch, { timeout: 1500 });
	} else {
		setTimeout(runPrefetch, 120);
	}
}

function getSystemPreferredTheme() {
	if (window.matchMedia && window.matchMedia("(prefers-color-scheme: light)").matches) {
		return "light";
	}
	return "dark";
}

function applyTheme(theme, persistManual = true) {
	const isDark = theme !== "light";
	document.documentElement.setAttribute("data-theme", isDark ? "dark" : "light");
	const themeMeta = document.getElementById("meta-theme-color") || document.querySelector('meta[name="theme-color"]');
	if (themeMeta) {
		themeMeta.setAttribute("content", isDark ? "#0d0f12" : "#ffffff");
	}
	els.themeToggle.textContent = isDark ? "Light" : "Dark";
	depsController.setTheme(isDark);
	if (persistManual) {
		announce(`Theme changed to ${isDark ? "dark" : "light"}`);
		try {
			localStorage.setItem("site-theme", isDark ? "dark" : "light");
		} catch {}
	}
}

function applyCollapsedPanelState(target, collapsed) {
	const btn = document.querySelector(`.panel-collapse-btn[data-target="${target}"]`);
	if (target === "docs-left") {
		els.docsSidebar.classList.toggle("is-collapsed", collapsed);
		els.viewDocs.classList.toggle("is-left-collapsed", collapsed);
		if (btn) { btn.textContent = collapsed ? ">" : "<"; }
	} else if (target === "docs-right") {
		els.docsTocPanel.classList.toggle("is-collapsed", collapsed);
		els.viewDocs.classList.toggle("is-right-collapsed", collapsed);
		if (btn) { btn.textContent = collapsed ? "<" : ">"; }
	} else if (target === "deps-left") {
		els.depsSidebar.classList.toggle("is-collapsed", collapsed);
		els.viewDeps.classList.toggle("is-left-collapsed", collapsed);
		if (btn) { btn.textContent = collapsed ? ">" : "<"; }
	} else if (target === "deps-right") {
		els.depsInspector.classList.toggle("is-collapsed", collapsed);
		els.viewDeps.classList.toggle("is-right-collapsed", collapsed);
		if (btn) { btn.textContent = collapsed ? "<" : ">"; }
	} else if (target === "downloads-left" && els.downloadsSidebar && els.viewDownloads) {
		els.downloadsSidebar.classList.toggle("is-collapsed", collapsed);
		els.viewDownloads.classList.toggle("is-left-collapsed", collapsed);
		if (btn) { btn.textContent = collapsed ? ">" : "<"; }
	}
}

async function init() {
	hydrateIcons();
	loadAppState();
	if (els.docsSearch && state.searchQuery) {
		els.docsSearch.value = state.searchQuery;
	}
	for (const [panelKey, isCollapsed] of Object.entries(state.collapsedPanels)) {
		if (isCollapsed) {
			applyCollapsedPanelState(panelKey, true);
		}
	}

	let manualTheme = null;
	try {
		const stored = localStorage.getItem("site-theme");
		if (stored === "light" || stored === "dark") {
			manualTheme = stored;
		}
	} catch {}
	applyTheme(manualTheme || getSystemPreferredTheme(), false);

	if (window.matchMedia) {
		const colorSchemeQuery = window.matchMedia("(prefers-color-scheme: light)");
		const onSystemThemeChange = (e) => {
			let hasManual = false;
			try {
				const s = localStorage.getItem("site-theme");
				hasManual = s === "light" || s === "dark";
			} catch {}
			if (!hasManual) {
				applyTheme(e.matches ? "light" : "dark", false);
			}
		};
		if (typeof colorSchemeQuery.addEventListener === "function") {
			colorSchemeQuery.addEventListener("change", onSystemThemeChange);
		} else if (typeof colorSchemeQuery.addListener === "function") {
			colorSchemeQuery.addListener(onSystemThemeChange);
		}
	}

	const updateOfflineIndicator = () => {
		if (els.offlineBadge) {
			els.offlineBadge.hidden = navigator.onLine !== false;
		}
	};
	updateOfflineIndicator();
	window.addEventListener("online", updateOfflineIndicator);
	window.addEventListener("offline", updateOfflineIndicator);

	if ("serviceWorker" in navigator && (window.location.protocol === "https:" || window.location.protocol === "http:")) {
		let pendingWorker = null;
		let refreshingOnControllerChange = false;
		let hadController = Boolean(navigator.serviceWorker.controller);
		const showSwUpdate = (worker) => {
			pendingWorker = worker;
			if (els.swUpdateBtn && worker) {
				els.swUpdateBtn.hidden = false;
			}
		};
		if (els.swUpdateBtn) {
			els.swUpdateBtn.addEventListener("click", () => {
				if (pendingWorker) {
					els.swUpdateBtn.disabled = true;
					pendingWorker.postMessage({ type: "SKIP_WAITING" });
				}
			});
		}
		navigator.serviceWorker.addEventListener("controllerchange", () => {
			if (!hadController) {
				hadController = true;
				return;
			}
			if (refreshingOnControllerChange) {
				return;
			}
			refreshingOnControllerChange = true;
			window.location.reload();
		});
		navigator.serviceWorker.register("sw.js", { scope: "./" }).then((reg) => {
			if (reg.waiting) {
				showSwUpdate(reg.waiting);
			}
			reg.addEventListener("updatefound", () => {
				const newWorker = reg.installing;
				if (!newWorker) {
					return;
				}
				newWorker.addEventListener("statechange", () => {
					if (newWorker.state === "installed" && navigator.serviceWorker.controller) {
						showSwUpdate(newWorker);
					}
				});
			});
		}).catch(() => {});
	}

	const onLinkHoverPrefetch = (e) => {
		const link = e.target && e.target.closest ? e.target.closest("a[data-doc-path]") : null;
		if (link && link.dataset.docPath) {
			prefetchTextFile(link.dataset.docPath);
		}
	};
	if (els.docContent) {
		els.docContent.addEventListener("mouseover", onLinkHoverPrefetch, { passive: true });
		els.docContent.addEventListener("focusin", onLinkHoverPrefetch, { passive: true });
	}
	if (els.docsNavList) {
		els.docsNavList.addEventListener("mouseover", (e) => {
			const btn = e.target && e.target.closest ? e.target.closest(".nav-item") : null;
			if (btn && btn.title) {
				prefetchTextFile(btn.title);
			}
		}, { passive: true });
	}

	els.themeToggle.addEventListener("click", () => {
		const current = document.documentElement.getAttribute("data-theme");
		applyTheme(current === "dark" ? "light" : "dark", true);
	});

	const navTabList = Array.from(els.navTabs);
	for (let i = 0; i < navTabList.length; i += 1) {
		const tab = navTabList[i];
		tab.addEventListener("click", () => {
			const targetView = tab.dataset.view;
			const isSameView = state.activeView === targetView;
			if (targetView === "dependencies") {
				if (isSameView) {
					if (window.location.hash === "#view=dependencies") {
						depsController.resetToInitialView();
					} else {
						window.location.hash = "#view=dependencies";
					}
				} else {
					const savedFile = depsController.selectedPath;
					const targetHash = savedFile ? `#view=dependencies&file=${encodeURIComponent(savedFile)}` : "#view=dependencies";
					if (window.location.hash === targetHash) {
						handleRoute();
					} else {
						window.location.hash = targetHash;
					}
				}
			} else if (targetView === "media") {
				if (isSameView) {
					if (window.location.hash === "#view=media") {
						mediaController.resetToInitialView();
					} else {
						window.location.hash = "#view=media";
					}
				} else {
					const savedMedia = mediaController.getActiveMediaPath();
					const targetHash = savedMedia ? `#view=media&media=${encodeURIComponent(savedMedia)}` : "#view=media";
					if (window.location.hash === targetHash) {
						handleRoute();
					} else {
						window.location.hash = targetHash;
					}
				}
			} else if (targetView === "downloads") {
				if (isSameView) {
					if (window.location.hash === "#view=downloads") {
						downloadsController.resetToInitialView();
					} else {
						window.location.hash = "#view=downloads";
					}
				} else {
					const savedTag = downloadsController.selectedTag;
					const targetHash = savedTag ? `#view=downloads&tag=${encodeURIComponent(savedTag)}` : "#view=downloads";
					if (window.location.hash === targetHash) {
						handleRoute();
					} else {
						window.location.hash = targetHash;
					}
				}
			} else if (isSameView) {
				state.docScrollPositions["README.md"] = 0;
				navigateToDoc("README.md", "");
				if (els.docMain) {
					els.docMain.scrollTop = 0;
				}
			} else {
				navigateToDoc(state.currentDocPath, state.currentSectionId);
			}
		});
		tab.addEventListener("keydown", (e) => {
			let nextIdx = -1;
			if (e.key === "ArrowRight") {
				nextIdx = (i + 1) % navTabList.length;
			} else if (e.key === "ArrowLeft") {
				nextIdx = (i - 1 + navTabList.length) % navTabList.length;
			} else if (e.key === "Home") {
				nextIdx = 0;
			} else if (e.key === "End") {
				nextIdx = navTabList.length - 1;
			}
			if (nextIdx >= 0) {
				e.preventDefault();
				navTabList[nextIdx].focus();
				navTabList[nextIdx].click();
			}
		});
	}

	els.sidebarToggle.addEventListener("click", () => {
		if (state.activeView === "docs") {
			toggleDrawer(els.docsSidebar, els.sidebarToggle);
		} else if (state.activeView === "dependencies") {
			toggleDrawer(els.depsSidebar, els.sidebarToggle);
		} else if (state.activeView === "downloads") {
			toggleDrawer(els.downloadsSidebar, els.sidebarToggle);
		}
	});

	if (els.docTocToggle) {
		els.docTocToggle.addEventListener("click", () => {
			toggleDrawer(els.docsTocPanel, els.docTocToggle);
		});
	}

	if (els.depsInspectorToggle) {
		els.depsInspectorToggle.addEventListener("click", () => {
			toggleDrawer(els.depsInspector, els.depsInspectorToggle);
		});
	}

	if (els.drawerBackdrop) {
		els.drawerBackdrop.addEventListener("click", () => {
			closeAllDrawers(true);
		});
	}

	for (const closeBtn of document.querySelectorAll(".drawer-close-btn")) {
		closeBtn.addEventListener("click", () => {
			closeAllDrawers(true);
		});
	}

	window.addEventListener("keydown", (e) => {
		if (mediaController.isLightboxOpen()) {
			return;
		}
		if (e.key === "Escape") {
			closeAllDrawers(true);
			return;
		}
		if (e.key === "Tab") {
			const openDrawer = document.querySelector(".sidebar-left.is-open, .sidebar-right.is-open");
			if (!openDrawer) {
				return;
			}
			const focusables = Array.from(openDrawer.querySelectorAll('button:not([disabled]):not([hidden]), a[href]:not([hidden]), input:not([disabled]):not([hidden]), select:not([disabled]):not([hidden]), [tabindex]:not([tabindex="-1"])'))
				.filter((el) => el.offsetParent !== null);
			if (focusables.length === 0) {
				return;
			}
			const first = focusables[0];
			const last = focusables[focusables.length - 1];
			if (e.shiftKey && (document.activeElement === first || !openDrawer.contains(document.activeElement))) {
				e.preventDefault();
				last.focus();
			} else if (!e.shiftKey && document.activeElement === last) {
				e.preventDefault();
				first.focus();
			}
		}
	});

	const collapseButtons = document.querySelectorAll(".panel-collapse-btn");
	for (const btn of collapseButtons) {
		btn.addEventListener("click", () => {
			const target = btn.dataset.target;
			const nextCollapsed = !state.collapsedPanels[target];
			state.collapsedPanels[target] = nextCollapsed;
			applyCollapsedPanelState(target, nextCollapsed);
			saveAppState();
			if (target === "docs-left" || target === "docs-right") {
				updateBackToTopPlacement();
			} else {
				depsController.renderer.resize();
			}
		});
	}

	let globalSearchDebounce = null;
	const triggerSidebarSearch = () => {
		if (state.fulltextActive) {
			clearTimeout(globalSearchDebounce);
			if (!state.searchQuery.trim()) {
				renderDocsSidebar();
				return;
			}
			globalSearchDebounce = setTimeout(() => {
				runGlobalDocsSearch(state.searchQuery);
			}, 160);
		} else {
			const count = renderDocsSidebar();
			announce(`${count} documentation files matching filter`);
		}
	};

	els.docsSearch.addEventListener("input", () => {
		state.searchQuery = els.docsSearch.value;
		saveAppState();
		triggerSidebarSearch();
	});

	if (els.docsModeFiles) {
		els.docsModeFiles.addEventListener("click", () => {
			state.fulltextActive = false;
			renderDocsSidebar();
		});
	}
	if (els.docsModeFulltext) {
		els.docsModeFulltext.addEventListener("click", () => {
			state.fulltextActive = true;
			syncSearchModeButtons();
			if (els.docsSearch.value.trim()) {
				runGlobalDocsSearch(els.docsSearch.value);
			} else if (els.docsSearch) {
				els.docsSearch.focus();
			}
		});
	}
	if (els.docsSearchScope) {
		els.docsSearchScope.addEventListener("change", () => {
			state.globalSearchScope = els.docsSearchScope.value || "all";
			if (state.fulltextActive && els.docsSearch.value.trim()) {
				runGlobalDocsSearch(els.docsSearch.value);
			}
		});
	}
	for (const [btn, key] of [
		[els.docsOptCase, "caseSensitive"],
		[els.docsOptWord, "wholeWord"],
		[els.docsOptRegex, "regex"]
	]) {
		if (btn) {
			btn.addEventListener("click", () => {
				state.globalSearchOptions[key] = !state.globalSearchOptions[key];
				syncOptionButtons(state.globalSearchOptions, els.docsOptCase, els.docsOptWord, els.docsOptRegex);
				if (state.fulltextActive && els.docsSearch.value.trim()) {
					runGlobalDocsSearch(els.docsSearch.value);
				}
			});
		}
	}

	if (els.docsFulltextBtn) {
		els.docsFulltextBtn.addEventListener("click", () => {
			runGlobalDocsSearch(els.docsSearch.value);
		});
	}

	for (const inputEl of [els.depsSearch, els.mediaSearch]) {
		if (inputEl) {
			inputEl.addEventListener("keydown", (e) => {
				if (e.key === "Enter" && inputEl.value.trim().toLowerCase() === "analysis") {
					e.preventDefault();
					window.location.hash = "#view=analysis";
				}
			});
		}
	}

	els.docsSearch.addEventListener("keydown", (e) => {
		if (e.key !== "Enter") {
			return;
		}
		const val = els.docsSearch.value.trim();
		if (!val) {
			return;
		}
		if (e.shiftKey) {
			e.preventDefault();
			runGlobalDocsSearch(val);
			return;
		}
		if (val.toLowerCase() === "analysis") {
			e.preventDefault();
			window.location.hash = "#view=analysis";
			return;
		}
		if (val.startsWith("#")) {
			e.preventDefault();
			navigateToDoc(state.currentDocPath, val.slice(1));
			return;
		}
		const hashIdx = val.indexOf("#");
		if (hashIdx > 0) {
			e.preventDefault();
			const docTarget = val.slice(0, hashIdx);
			const secTarget = val.slice(hashIdx + 1);
			navigateToDoc(docTarget, secTarget);
			return;
		}
		const match = state.docsList.find((d) => d.path.toLowerCase() === val.toLowerCase() || d.title.toLowerCase() === val.toLowerCase());
		if (match) {
			e.preventDefault();
			navigateToDoc(match.path, "");
		}
	});

	if (els.docCopyMarkdown) {
		const copyMdHtml = iconSvg("copy", 13);
		const checkMdHtml = iconSvg("check", 13);
		let copyMdTimer = null;
		els.docCopyMarkdown.addEventListener("click", async () => {
			if (!state.currentDocRaw || !navigator.clipboard) {
				return;
			}
			try {
				await navigator.clipboard.writeText(state.currentDocRaw);
				els.docCopyMarkdown.innerHTML = checkMdHtml;
				els.docCopyMarkdown.classList.add("is-copied");
				els.docCopyMarkdown.title = "Copied";
				announce("Raw Markdown copied to clipboard");
				clearTimeout(copyMdTimer);
				copyMdTimer = setTimeout(() => {
					els.docCopyMarkdown.innerHTML = copyMdHtml;
					els.docCopyMarkdown.classList.remove("is-copied");
					els.docCopyMarkdown.title = "Copy raw Markdown";
				}, 1200);
			} catch {}
		});
	}

	if (els.docDownloadMarkdown) {
		els.docDownloadMarkdown.addEventListener("click", () => {
			if (!state.currentDocRaw) {
				return;
			}
			const fileName = (state.currentDocPath || "README.md").split("/").pop() || "document.md";
			const blob = new Blob([state.currentDocRaw], { type: "text/markdown;charset=utf-8" });
			const url = URL.createObjectURL(blob);
			const a = document.createElement("a");
			a.href = url;
			a.download = fileName;
			document.body.appendChild(a);
			a.click();
			a.remove();
			URL.revokeObjectURL(url);
		});
	}

	if (els.docPrint) {
		els.docPrint.addEventListener("click", () => {
			window.print();
		});
	}

	if (els.docCopyPermalink) {
		const copyIconHtml = iconSvg("link", 13);
		const checkIconHtml = iconSvg("check", 13);
		let copyResetTimer = null;
		els.docCopyPermalink.addEventListener("click", async () => {
			const hash = `#doc=${encodeURIComponent(state.currentDocPath)}${state.currentSectionId ? `&section=${encodeURIComponent(state.currentSectionId)}` : ""}`;
			const baseUrl = new URL("./", window.location.href).href.split("#")[0].split("?")[0];
			const url = `${baseUrl}${hash}`;
			if (navigator.clipboard) {
				try {
					await navigator.clipboard.writeText(url);
					els.docCopyPermalink.innerHTML = checkIconHtml;
					els.docCopyPermalink.classList.add("is-copied");
					els.docCopyPermalink.title = "Copied";
					clearTimeout(copyResetTimer);
					copyResetTimer = setTimeout(() => {
						els.docCopyPermalink.innerHTML = copyIconHtml;
						els.docCopyPermalink.classList.remove("is-copied");
						els.docCopyPermalink.title = "Copy permalink";
					}, 1200);
				} catch {}
			}
		});
	}

	if (els.docContentSearch) {
		let docSearchTimer = null;
		els.docContentSearch.addEventListener("input", () => {
			clearTimeout(docSearchTimer);
			docSearchTimer = setTimeout(() => {
				runDocContentSearch(els.docContentSearch.value);
			}, 120);
		});
		els.docContentSearch.addEventListener("keydown", (e) => {
			if (e.key === "Escape") {
				e.preventDefault();
				els.docContentSearch.value = "";
				clearDocContentSearch();
				return;
			}
			if (e.key === "Enter" && state.docSearchHits.length > 0) {
				e.preventDefault();
				focusDocSearchMatch(state.docSearchIndex + (e.shiftKey ? -1 : 1));
			}
		});
	}
	for (const [btn, key] of [
		[els.docOptCase, "caseSensitive"],
		[els.docOptWord, "wholeWord"],
		[els.docOptRegex, "regex"]
	]) {
		if (btn) {
			btn.addEventListener("click", () => {
				state.docSearchOptions[key] = !state.docSearchOptions[key];
				syncOptionButtons(state.docSearchOptions, els.docOptCase, els.docOptWord, els.docOptRegex);
				if (els.docContentSearch && els.docContentSearch.value.trim()) {
					runDocContentSearch(els.docContentSearch.value);
				}
			});
		}
	}
	if (els.docContentSearchClear) {
		els.docContentSearchClear.addEventListener("click", () => {
			if (els.docContentSearch) {
				els.docContentSearch.value = "";
			}
			clearDocContentSearch();
		});
	}
	if (els.docContentSearchPrev) {
		els.docContentSearchPrev.addEventListener("click", () => {
			focusDocSearchMatch(state.docSearchIndex - 1);
		});
	}
	if (els.docContentSearchNext) {
		els.docContentSearchNext.addEventListener("click", () => {
			focusDocSearchMatch(state.docSearchIndex + 1);
		});
	}

	if (els.docMain) {
		let docScrollTimer = null;
		let scrollspyRaf = 0;
		els.docMain.addEventListener("scroll", () => {
			updateBackToTopButton();
			updateReadingProgress();
			if (!scrollspyRaf) {
				scrollspyRaf = requestAnimationFrame(() => {
					scrollspyRaf = 0;
					updateTocScrollspy();
				});
			}
			clearTimeout(docScrollTimer);
			docScrollTimer = setTimeout(() => {
				if (state.currentDocPath) {
					state.docScrollPositions[state.currentDocPath] = els.docMain.scrollTop;
					saveAppState();
				}
			}, 180);
		}, { passive: true });
		}
	if (els.mediaScrollArea) {
		els.mediaScrollArea.addEventListener("scroll", () => updateBackToTopButton(), { passive: true });
	}
	if (els.downloadsMain) {
		els.downloadsMain.addEventListener("scroll", () => updateBackToTopButton(), { passive: true });
	}
	if (els.backToTop) {
		els.backToTop.addEventListener("click", () => {
			const container = getActiveScrollContainer();
			if (container) {
				container.scrollTo({ top: 0, behavior: "smooth" });
				updateBackToTopButton();
			}
		});
	}
	window.addEventListener("resize", () => {
		updateBackToTopPlacement();
		updateBackToTopButton();
		normalizeWideTables();
	}, { passive: true });

	window.addEventListener("keydown", (e) => {
		if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "k" && state.activeView === "docs") {
			e.preventDefault();
			state.fulltextActive = true;
			syncSearchModeButtons();
			if (els.docsSearch) {
				els.docsSearch.focus();
				els.docsSearch.select();
			}
			return;
		}
		if (e.key === "F3" && state.activeView === "docs" && state.docSearchHits.length > 0) {
			e.preventDefault();
			focusDocSearchMatch(state.docSearchIndex + (e.shiftKey ? -1 : 1));
			return;
		}
		if (e.key !== "/") {
			return;
		}
		const activeTag = document.activeElement ? document.activeElement.tagName : "";
		if (activeTag === "INPUT" || activeTag === "TEXTAREA" || activeTag === "SELECT") {
			return;
		}
		let activeInput = null;
		if (state.activeView === "docs") {
			activeInput = els.docsSearch;
		} else if (state.activeView === "media") {
			activeInput = els.mediaSearch;
		} else if (state.activeView === "dependencies") {
			activeInput = els.depsSearch;
		} else if (state.activeView === "downloads") {
			activeInput = document.getElementById("dl-search-input");
		} else if (state.activeView === "analysis") {
			activeInput = document.getElementById("analysis-filter-input");
		}
		if (activeInput) {
			e.preventDefault();
			activeInput.focus();
		}
	});

	window.addEventListener("hashchange", () => {
		handleRoute();
	});

	if (els.docsNavLoading) {
		els.docsNavLoading.hidden = false;
	}
	const navTimeout = setTimeout(() => {
		if (els.docsNavLoading && !els.docsNavLoading.hidden) {
			els.docsNavLoading.hidden = true;
			console.warn("[app] Navigation discovery exceeded 15000ms timeout; stopping loading indicator.");
		}
	}, 15000);
	const navSlowTimer = setTimeout(() => {
		console.error("[app] Navigation discovery exceeded 30s.");
	}, 30000);
	await handleRoute();
	loadMetadataHeader();
	const discoveryPromise = discoverDocumentation((partialList) => {
		state.docsList = partialList;
		renderDocsSidebar();
		renderDocFooterNav();
	});
	state.docsList = await discoveryPromise;
	clearTimeout(navTimeout);
	clearTimeout(navSlowTimer);
	if (els.docsNavLoading) {
		els.docsNavLoading.hidden = true;
	}
	renderDocsSidebar();
	renderDocFooterNav();
	if (state.activeView === "analysis") {
		analysisController.load(state.docsList, true);
	}
	scheduleAdjacentDocPrefetch(state.currentDocPath);
}

init();
