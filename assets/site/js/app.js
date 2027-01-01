import { discoverDocumentation, fetchTextFile, fetchJsonFile, hasCachedTextFile, prefetchTextFile } from "./docsLoader.js";
import { renderMarkdownDocument, hydrateDeferredMath, normalizePath, escapeHtml } from "./markdown.js";
import { DependenciesController } from "./dependenciesView.js";
import { MediaController } from "./mediaView.js";
import { AnalysisController } from "./analysisView.js";

const APP_PREFS_KEY = "site-app-state-v1";

const state = {
	activeView: "docs",
	currentDocPath: "README.md",
	currentSectionId: "",
	renderedDocPath: "",
	renderToken: 0,
	docsList: [],
	searchQuery: "",
	repoBaseUrl: "https://github.com/Wartets/Relativity-Simulator",
	repoBranch: "main",
	docSearchMatches: [],
	docSearchIndex: -1,
	collapsedPanels: {
		"docs-left": false,
		"docs-right": false,
		"deps-left": false,
		"deps-right": false
	},
	collapsedDocGroups: {},
	docScrollPositions: {},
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
			state.collapsedDocGroups = p.collapsedDocGroups;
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
	themeToggle: document.getElementById("theme-toggle"),
	sidebarToggle: document.getElementById("sidebar-toggle"),
	drawerBackdrop: document.getElementById("drawer-backdrop"),
	docTocToggle: document.getElementById("doc-toc-toggle"),
	depsInspectorToggle: document.getElementById("deps-inspector-toggle"),
	docsSearch: document.getElementById("docs-search"),
	depsSearch: document.getElementById("deps-search"),
	mediaSearch: document.getElementById("media-search"),
	navTabs: document.querySelectorAll(".nav-tab"),
	viewDocs: document.getElementById("view-docs"),
	viewMedia: document.getElementById("view-media"),
	viewDeps: document.getElementById("view-dependencies"),
	viewAnalysis: document.getElementById("view-analysis"),
	docsSidebar: document.getElementById("docs-sidebar"),
	docsTocPanel: document.getElementById("docs-toc-panel"),
	depsSidebar: document.getElementById("deps-sidebar"),
	depsInspector: document.getElementById("deps-inspector"),
	docsNavLoading: document.getElementById("docs-nav-loading"),
	docLoading: document.getElementById("doc-loading"),
	docsNavList: document.getElementById("docs-nav-list"),
	docBreadcrumb: document.getElementById("doc-breadcrumb"),
	docStats: document.getElementById("doc-stats"),
	docReadingProgress: document.getElementById("doc-reading-progress"),
	docReadingProgressBar: document.getElementById("doc-reading-progress-bar"),
	docCopyPermalink: document.getElementById("doc-copy-permalink"),
	docOpenGithub: document.getElementById("doc-open-github"),
	docContentSearch: document.getElementById("doc-content-search"),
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

function parseHash() {
	const raw = window.location.hash.replace(/^#/, "");
	if (raw && !raw.includes("=")) {
		return {
			view: "docs",
			doc: state.currentDocPath || "README.md",
			section: decodeURIComponent(raw),
			file: "",
			media: ""
		};
	}
	const params = new URLSearchParams(raw);
	return {
		view: params.get("view") || "docs",
		doc: params.get("doc") ? normalizePath(params.get("doc")) : "README.md",
		section: params.get("section") || "",
		file: params.get("file") || "",
		media: params.get("media") ? normalizePath(params.get("media")) : ""
	};
}

function closeAllDrawers(restoreFocus = false) {
	els.docsSidebar.classList.remove("is-open");
	els.docsTocPanel.classList.remove("is-open");
	els.depsSidebar.classList.remove("is-open");
	els.depsInspector.classList.remove("is-open");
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
	if (els.viewAnalysis) {
		els.viewAnalysis.hidden = viewName !== "analysis";
	}

	if (els.sidebarToggle) {
		els.sidebarToggle.hidden = viewName === "media" || viewName === "analysis";
	}
	if (els.docReadingProgress) {
		els.docReadingProgress.hidden = viewName !== "docs";
	}

	if (viewName === "media") {
		mediaController.load(state.docsList);
	} else if (viewName === "dependencies") {
		depsController.load().then(() => {
			depsController.renderer.resize();
		});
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
	if (state.activeView === "analysis" && els.viewAnalysis) {
		return els.viewAnalysis.querySelector(".analysis-scroll-area");
	}
	return null;
}

function updateBackToTopVisibility() {
	if (!els.backToTop) {
		return;
	}
	const container = getActiveScrollContainer();
	const visible = Boolean(container && container.scrollTop > 260);
	els.backToTop.classList.toggle("is-visible", visible);
}

function renderDocsSidebar() {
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
	const marks = els.docContent ? els.docContent.querySelectorAll("mark.doc-search-hit") : [];
	for (const mark of marks) {
		const parent = mark.parentNode;
		if (parent) {
			parent.replaceChild(document.createTextNode(mark.textContent), mark);
			parent.normalize();
		}
	}
	state.docSearchMatches = [];
	state.docSearchIndex = -1;
	if (els.docContentSearchControls) {
		els.docContentSearchControls.hidden = true;
	}
	if (els.docContentSearchCount) {
		els.docContentSearchCount.textContent = "0 / 0";
	}
}

function focusDocSearchMatch(index) {
	const total = state.docSearchMatches.length;
	if (total === 0) {
		if (els.docContentSearchCount) {
			els.docContentSearchCount.textContent = "0 / 0";
		}
		return;
	}
	const next = ((index % total) + total) % total;
	for (let i = 0; i < total; i += 1) {
		state.docSearchMatches[i].classList.toggle("is-current", i === next);
	}
	state.docSearchIndex = next;
	if (els.docContentSearchCount) {
		els.docContentSearchCount.textContent = `${next + 1} / ${total}`;
	}
	state.docSearchMatches[next].scrollIntoView({ behavior: "auto", block: "center" });
}

function runDocContentSearch(query) {
	clearDocContentSearch();
	const trimmed = String(query || "").trim();
	if (!trimmed || !els.docContent) {
		return;
	}
	const lowerQuery = trimmed.toLowerCase();
	const qLen = lowerQuery.length;
	const walker = document.createTreeWalker(els.docContent, NodeFilter.SHOW_TEXT, {
		acceptNode(node) {
			if (!node.nodeValue || !node.nodeValue.trim()) {
				return NodeFilter.FILTER_REJECT;
			}
			const parent = node.parentElement;
			if (!parent || parent.closest(".katex, .code-copy-btn, .heading-anchor, script, style")) {
				return NodeFilter.FILTER_REJECT;
			}
			return NodeFilter.FILTER_ACCEPT;
		}
	});
	const textNodes = [];
	let currentNode = null;
	while ((currentNode = walker.nextNode()) !== null) {
		textNodes.push(currentNode);
	}

	for (const textNode of textNodes) {
		const text = textNode.nodeValue;
		const lowerText = text.toLowerCase();
		let pos = lowerText.indexOf(lowerQuery);
		if (pos === -1) {
			continue;
		}
		const frag = document.createDocumentFragment();
		let lastIdx = 0;
		while (pos !== -1) {
			if (pos > lastIdx) {
				frag.appendChild(document.createTextNode(text.slice(lastIdx, pos)));
			}
			const mark = document.createElement("mark");
			mark.className = "doc-search-hit";
			mark.textContent = text.slice(pos, pos + qLen);
			frag.appendChild(mark);
			state.docSearchMatches.push(mark);
			lastIdx = pos + qLen;
			pos = lowerText.indexOf(lowerQuery, lastIdx);
		}
		if (lastIdx < text.length) {
			frag.appendChild(document.createTextNode(text.slice(lastIdx)));
		}
		if (textNode.parentNode) {
			textNode.parentNode.replaceChild(frag, textNode);
		}
	}

	if (els.docContentSearchControls) {
		els.docContentSearchControls.hidden = false;
	}
	if (state.docSearchMatches.length > 0) {
		focusDocSearchMatch(0);
		announce(`${state.docSearchMatches.length} matches found in document`);
	} else {
		if (els.docContentSearchCount) {
			els.docContentSearchCount.textContent = "0 / 0";
		}
		announce("No matches found in document");
	}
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

function observeFooterAvoidance(footerEl, rootEl) {
	if (!footerEl || !rootEl || typeof IntersectionObserver === "undefined") {
		return;
	}
	const thresholds = [0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1];
	const observer = new IntersectionObserver((entries) => {
		if (!els.backToTop || getActiveScrollContainer() !== rootEl) {
			return;
		}
		for (const entry of entries) {
			if (entry.isIntersecting) {
				const lifted = Math.max(backToTopBaseBottom, Math.round(window.innerHeight - entry.boundingClientRect.top + 12));
				els.backToTop.style.bottom = `${lifted}px`;
			} else {
				els.backToTop.style.bottom = `${backToTopBaseBottom}px`;
			}
		}
	}, { root: rootEl, threshold: thresholds });
	observer.observe(footerEl);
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
		scrollToDocSection(sectionId);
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
		const { html, toc, tokens, stats } = renderMarkdownDocument(raw, cleanPath, state.repoBaseUrl);
		els.docContent.innerHTML = html;
		state.renderedDocPath = cleanPath;
		updateDocStats(stats);
		renderToc(toc);
		renderDocFooterNav();
		normalizeWideTables();
		scheduleAdjacentDocPrefetch(cleanPath);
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

		if (els.docContentSearch && els.docContentSearch.value.trim()) {
			runDocContentSearch(els.docContentSearch.value);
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

		if (sectionId) {
			scrollToDocSection(sectionId);
		} else if (els.docMain && Number.isFinite(state.docScrollPositions[cleanPath])) {
			els.docMain.scrollTop = state.docScrollPositions[cleanPath];
			updateBackToTopButton();
		} else {
			scrollToDocSection("");
		}
		updateReadingProgress();
	} catch (err) {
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

function navigateToDoc(docPath, sectionId = "") {
	const cleanPath = normalizePath(docPath || "README.md");
	const hash = `#doc=${encodeURIComponent(cleanPath)}${sectionId ? `&section=${encodeURIComponent(sectionId)}` : ""}`;
	if (state.activeView !== "docs") {
		setActiveView("docs");
	}
	if (cleanPath === state.renderedDocPath && els.docContent.innerHTML !== "") {
		if (window.location.hash !== hash) {
			history.replaceState(null, "", hash);
		}
		scrollToDocSection(sectionId);
		return;
	}
	if (window.location.hash === hash) {
		openDocument(cleanPath, sectionId);
	} else {
		window.location.hash = hash;
	}
}

async function loadMetadataHeader() {
	try {
		const json = await fetchJsonFile("docs/dependencies.json");
		if (json && json.metadata) {
			if (json.metadata.projectName) {
				els.brandTitle.textContent = json.metadata.projectName;
				document.title = json.metadata.projectName;
			}
			if (json.metadata.projectVersion) {
				els.versionBadge.textContent = `v${json.metadata.projectVersion}`;
				els.versionBadge.hidden = false;
			}
			if (json.metadata.git && json.metadata.git.remoteUrl) {
				const m = String(json.metadata.git.remoteUrl).match(/github\.com[:/]([^/]+)\/([^/.\s]+)/i);
				if (m) {
					state.repoBaseUrl = `https://github.com/${m[1]}/${m[2].replace(/\.git$/i, "")}`;
					if (els.githubRepoLink) {
						els.githubRepoLink.href = state.repoBaseUrl;
					}
				}
			}
			if (json.metadata.git && json.metadata.git.branch && json.metadata.git.branch !== "HEAD") {
				state.repoBranch = json.metadata.git.branch;
			}
			updateDocGithubLink(state.currentDocPath);
		}
	} catch {
		const readmeEntry = state.docsList.find((d) => d.path === "README.md");
		if (readmeEntry) {
			els.brandTitle.textContent = readmeEntry.title;
			document.title = readmeEntry.title;
		}
	}
}

async function handleRoute() {
	const hasExplicitHash = window.location.hash && window.location.hash.length > 1;
	const route = parseHash();
	if (!hasExplicitHash) {
		const saved = loadAppState();
		if (saved) {
			if (saved.activeView === "dependencies") {
				route.view = "dependencies";
			} else if (saved.activeView === "media") {
				route.view = "media";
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
		}
	} else if (route.view === "media") {
		setActiveView("media");
		if (route.media) {
			mediaController.load(state.docsList).then(() => {
				mediaController.openMediaByPath(route.media);
			});
		}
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
	}
}

async function init() {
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

	if ("serviceWorker" in navigator && (window.location.protocol === "https:" || window.location.protocol === "http:")) {
		navigator.serviceWorker.register("sw.js", { scope: "./" }).catch(() => {});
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
			if (targetView === "dependencies") {
				window.location.hash = "#view=dependencies";
			} else if (targetView === "media") {
				window.location.hash = "#view=media";
			} else {
				navigateToDoc(state.currentDocPath, "");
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
		if (e.key === "Escape") {
			closeAllDrawers(true);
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

	els.docsSearch.addEventListener("input", () => {
		state.searchQuery = els.docsSearch.value;
		saveAppState();
		const count = renderDocsSidebar();
		announce(`${count} documentation files matching filter`);
	});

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

	if (els.docCopyPermalink) {
		const copyIconHtml = els.docCopyPermalink.innerHTML;
		const checkIconHtml = '<svg width="13" height="13" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M3 8.5l3.5 3.5L13 4.5"></path></svg>';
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
			if (e.key === "Enter" && state.docSearchMatches.length > 0) {
				e.preventDefault();
				focusDocSearchMatch(state.docSearchIndex + (e.shiftKey ? -1 : 1));
			}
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
		observeFooterAvoidance(els.docFooterNav, els.docMain);
	}
	if (els.mediaScrollArea) {
		els.mediaScrollArea.addEventListener("scroll", () => updateBackToTopButton(), { passive: true });
		observeFooterAvoidance(document.getElementById("media-pagination"), els.mediaScrollArea);
	}
	if (els.backToTop) {
		els.backToTop.addEventListener("click", () => {
			const container = getActiveScrollContainer();
			if (container) {
				container.scrollTop = 0;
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
		const activeInput = state.activeView === "docs"
			? els.docsSearch
			: state.activeView === "media"
				? els.mediaSearch
				: els.depsSearch;
		if (e.key === "/" && document.activeElement !== activeInput) {
			e.preventDefault();
			if (activeInput) {
				activeInput.focus();
			}
		}
	});

	window.addEventListener("hashchange", () => {
		handleRoute();
	});

	if (els.docMain) {
		els.docMain.addEventListener("scroll", updateBackToTopVisibility, { passive: true });
	}
	if (els.mediaScrollArea) {
		els.mediaScrollArea.addEventListener("scroll", updateBackToTopVisibility, { passive: true });
	}
	if (els.backToTop) {
		els.backToTop.addEventListener("click", () => {
			const container = getActiveScrollContainer();
			if (container) {
				container.scrollTo({ top: 0, behavior: "smooth" });
			}
		});
	}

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
