import { escapeHtml } from "./markdown.js";
import { fetchJsonFile } from "./docsLoader.js";
import {
	DEFAULT_PHYSICS_CONFIG,
	DependencyGraphRenderer,
	dampingToSlider,
	logValueToSlider,
	powerValueToSlider,
	sliderToDamping,
	sliderToLogValue,
	sliderToPowerValue
} from "./graphRenderer.js";

const DEPS_PREFS_KEY = "site-deps-prefs-v2";

export class DependenciesController {
	constructor(onSelectCallback) {
		this.data = null;
		this.loaded = false;
		this.loadingPromise = null;
		this.selectedPath = null;
		this.searchQuery = "";
		this.languageFilter = "";
		this.categoryFilter = "";
		this.pendingCameraRestore = null;
		this.onSelectCallback = onSelectCallback;

		this.treeContainer = document.getElementById("deps-tree-list");
		this.searchInput = document.getElementById("deps-search");
		this.langSelect = document.getElementById("deps-language-filter");
		this.catSelect = document.getElementById("deps-category-filter");
		this.layoutSelect = document.getElementById("deps-layout-select");
		this.dragNodesCheckbox = document.getElementById("deps-drag-nodes");
		this.hideIsolatedCheckbox = document.getElementById("deps-hide-isolated");
		this.isolateSelectionCheckbox = document.getElementById("deps-isolate-selection");
		this.nodeColorSelect = document.getElementById("deps-node-color-mode");
		this.edgeColorSelect = document.getElementById("deps-edge-color-mode");
		this.spacingRange = document.getElementById("deps-spacing-range");
		this.nodeSizeRange = document.getElementById("deps-nodesize-range");
		this.edgeAlphaRange = document.getElementById("deps-edgealpha-range");
		this.showLabelsCheckbox = document.getElementById("deps-show-labels");
		this.showClustersCheckbox = document.getElementById("deps-show-clusters");
		this.showArrowsCheckbox = document.getElementById("deps-show-arrows");
		this.edgesFocusOnlyCheckbox = document.getElementById("deps-edges-focus-only");
		this.legendItemsEl = document.getElementById("graph-legend-items");
		this.viewDeps = document.getElementById("view-dependencies");
		this.controlsToggleBtn = document.getElementById("deps-controls-toggle");
		this.inspectorToggleBtn = document.getElementById("deps-inspector-toggle");
		this.drawerBackdrop = document.getElementById("drawer-backdrop");
		this.depsSidebar = document.getElementById("deps-sidebar");
		this.zoomOutBtn = document.getElementById("deps-zoom-out");
		this.zoomInBtn = document.getElementById("deps-zoom-in");
		this.resetBtn = document.getElementById("deps-reset-camera");
		this.rerunPhysicsBtn = document.getElementById("deps-rerun-physics");
		this.resetDefaultsBtn = document.getElementById("deps-reset-defaults");
		this.exportPngBtn = document.getElementById("deps-export-png");
		this.livePhysicsCheckbox = document.getElementById("deps-live-physics");
		this.repulsionRange = document.getElementById("deps-repulsion-range");
		this.springRange = document.getElementById("deps-spring-range");
		this.dampingRange = document.getElementById("deps-damping-range");
		this.gravityRange = document.getElementById("deps-gravity-range");
		this.spacingValEl = document.getElementById("deps-spacing-val");
		this.nodeSizeValEl = document.getElementById("deps-nodesize-val");
		this.edgeAlphaValEl = document.getElementById("deps-edgealpha-val");
		this.repulsionValEl = document.getElementById("deps-repulsion-val");
		this.springValEl = document.getElementById("deps-spring-val");
		this.dampingValEl = document.getElementById("deps-damping-val");
		this.gravityValEl = document.getElementById("deps-gravity-val");
		this.overviewBtn = document.getElementById("deps-overview-btn");
		this.toolbarStats = document.getElementById("deps-toolbar-stats");
		this.versionMeta = document.getElementById("deps-version-meta");
		this.inspectorPanel = document.getElementById("deps-inspector");
		this.inspectorTitle = document.getElementById("inspector-title");
		this.inspectorBody = document.getElementById("inspector-body");
		this.loadingOverlay = document.getElementById("graph-loading-overlay");
		this.statusBanner = document.getElementById("graph-status-banner");
		this.tooltipEl = document.getElementById("graph-tooltip");
		this.zoomReadoutEl = document.getElementById("graph-zoom-readout");
		this.repoBaseUrl = "https://github.com/Wartets/Relativity-Simulator";
		this.repoBranch = "main";

		this.renderer = new DependencyGraphRenderer(
			document.getElementById("graph-gl-canvas"),
			document.getElementById("graph-label-canvas"),
			{
				onSelectNode: (path) => this.selectFile(path, false),
				onHoverNode: (path, sx, sy) => this.updateTooltip(path, sx, sy),
				onZoomChange: (zoom) => {
					if (this.zoomReadoutEl) {
						this.zoomReadoutEl.textContent = `${Math.round(zoom * 100)}%`;
					}
					this.savePreferences();
				}
			}
		);

		this.sliderTooltipEl = document.createElement("div");
		this.sliderTooltipEl.className = "slider-tooltip";
		this.sliderTooltipEl.hidden = true;
		document.body.appendChild(this.sliderTooltipEl);
		this.activeTooltipSlider = null;

		this.initControlDefaults();
		this.restorePreferences();
		this.updateSliderLabels();
		this.bindControls();
		this.bindSliderTooltips();
	}

	formatCompactScale(val) {
		if (val >= 10) {
			return `${val.toFixed(1)}x`;
		}
		if (val >= 0.1) {
			return `${val.toFixed(2)}x`;
		}
		return `${val.toFixed(3)}x`;
	}

	getSliderDisplayValue(el) {
		if (!el) {
			return "";
		}
		if (el === this.spacingRange) {
			return this.formatCompactScale(sliderToLogValue(el.value, DEFAULT_PHYSICS_CONFIG.spacingMin, DEFAULT_PHYSICS_CONFIG.spacingMax));
		}
		if (el === this.nodeSizeRange) {
			return `${Number(el.value).toFixed(1)}x`;
		}
		if (el === this.edgeAlphaRange) {
			return `${(Number(el.value) * 100).toFixed(1)}%`;
		}
		if (el === this.repulsionRange) {
			return this.formatCompactScale(sliderToLogValue(el.value, DEFAULT_PHYSICS_CONFIG.repulsionMin, DEFAULT_PHYSICS_CONFIG.repulsionMax));
		}
		if (el === this.springRange) {
			return this.formatCompactScale(sliderToLogValue(el.value, DEFAULT_PHYSICS_CONFIG.springMin, DEFAULT_PHYSICS_CONFIG.springMax));
		}
		if (el === this.dampingRange) {
			return sliderToDamping(el.value).toFixed(4);
		}
		if (el === this.gravityRange) {
			return this.formatCompactScale(sliderToPowerValue(el.value, DEFAULT_PHYSICS_CONFIG.gravityMin, DEFAULT_PHYSICS_CONFIG.gravityMax));
		}
		return String(el.value);
	}

	showSliderTooltip(el) {
		if (!this.sliderTooltipEl || !el) {
			return;
		}
		const rect = el.getBoundingClientRect();
		if (rect.width <= 0) {
			return;
		}
		const min = Number(el.min || 0);
		const max = Number(el.max || 1);
		const ratio = max > min ? (Number(el.value) - min) / (max - min) : 0.5;
		const rawX = rect.left + 6 + ratio * Math.max(0, rect.width - 12);
		const thumbX = Math.min(window.innerWidth - 28, Math.max(28, rawX));
		this.sliderTooltipEl.textContent = this.getSliderDisplayValue(el);
		this.sliderTooltipEl.style.left = `${thumbX}px`;
		this.sliderTooltipEl.style.top = `${rect.bottom + 6}px`;
		this.sliderTooltipEl.hidden = false;
	}

	bindSliderTooltips() {
		const sliders = [
			this.spacingRange,
			this.nodeSizeRange,
			this.edgeAlphaRange,
			this.repulsionRange,
			this.springRange,
			this.dampingRange,
			this.gravityRange
		];
		for (const el of sliders) {
			if (!el) {
				continue;
			}
			el.addEventListener("pointerenter", () => this.showSliderTooltip(el));
			el.addEventListener("pointerdown", () => {
				this.activeTooltipSlider = el;
				this.showSliderTooltip(el);
			});
			el.addEventListener("input", () => this.showSliderTooltip(el));
			el.addEventListener("focus", () => this.showSliderTooltip(el));
			el.addEventListener("pointerleave", () => {
				if (this.activeTooltipSlider !== el) {
					this.sliderTooltipEl.hidden = true;
				}
			});
			el.addEventListener("blur", () => {
				if (this.activeTooltipSlider !== el) {
					this.sliderTooltipEl.hidden = true;
				}
			});
		}
		window.addEventListener("pointerup", () => {
			if (this.activeTooltipSlider) {
				this.activeTooltipSlider = null;
				this.sliderTooltipEl.hidden = true;
			}
		});
		window.addEventListener("pointercancel", () => {
			if (this.activeTooltipSlider) {
				this.activeTooltipSlider = null;
				this.sliderTooltipEl.hidden = true;
			}
		});
	}

	initControlDefaults() {
		const applyRange = (el, min, max, step, val) => {
			if (!el) {
				return;
			}
			el.min = String(min);
			el.max = String(max);
			el.step = String(step);
			el.value = String(val);
		};
		applyRange(this.spacingRange, 0, 1, 0.001, logValueToSlider(DEFAULT_PHYSICS_CONFIG.spacingScale, DEFAULT_PHYSICS_CONFIG.spacingMin, DEFAULT_PHYSICS_CONFIG.spacingMax));
		applyRange(this.nodeSizeRange, DEFAULT_PHYSICS_CONFIG.nodeMin, DEFAULT_PHYSICS_CONFIG.nodeMax, DEFAULT_PHYSICS_CONFIG.nodeStep, DEFAULT_PHYSICS_CONFIG.nodeScale);
		applyRange(this.edgeAlphaRange, DEFAULT_PHYSICS_CONFIG.edgeAlphaMin, DEFAULT_PHYSICS_CONFIG.edgeAlphaMax, DEFAULT_PHYSICS_CONFIG.edgeAlphaStep, DEFAULT_PHYSICS_CONFIG.edgeAlpha);
		applyRange(this.repulsionRange, 0, 1, 0.001, logValueToSlider(DEFAULT_PHYSICS_CONFIG.repulsionScale, DEFAULT_PHYSICS_CONFIG.repulsionMin, DEFAULT_PHYSICS_CONFIG.repulsionMax));
		applyRange(this.springRange, 0, 1, 0.001, logValueToSlider(DEFAULT_PHYSICS_CONFIG.springScale, DEFAULT_PHYSICS_CONFIG.springMin, DEFAULT_PHYSICS_CONFIG.springMax));
		applyRange(this.gravityRange, 0, 1, 0.001, powerValueToSlider(DEFAULT_PHYSICS_CONFIG.gravityScale, DEFAULT_PHYSICS_CONFIG.gravityMin, DEFAULT_PHYSICS_CONFIG.gravityMax));
		applyRange(this.dampingRange, 0, 1, 0.001, dampingToSlider(DEFAULT_PHYSICS_CONFIG.damping));
	}

	updateSliderLabels() {
		const pairs = [
			[this.spacingValEl, this.spacingRange],
			[this.nodeSizeValEl, this.nodeSizeRange],
			[this.edgeAlphaValEl, this.edgeAlphaRange],
			[this.repulsionValEl, this.repulsionRange],
			[this.springValEl, this.springRange],
			[this.dampingValEl, this.dampingRange],
			[this.gravityValEl, this.gravityRange]
		];
		for (const [valEl, rangeEl] of pairs) {
			if (valEl && rangeEl) {
				const text = this.getSliderDisplayValue(rangeEl);
				valEl.textContent = text;
				rangeEl.title = text;
			}
		}
	}

	restorePreferences() {
		try {
			const raw = localStorage.getItem(DEPS_PREFS_KEY);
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
			if (typeof p.languageFilter === "string") { this.languageFilter = p.languageFilter; }
			if (typeof p.categoryFilter === "string") { this.categoryFilter = p.categoryFilter; }
			if (typeof p.selectedPath === "string" && p.selectedPath) { this.selectedPath = p.selectedPath; }
			if (typeof p.layoutMode === "string" && this.layoutSelect) {
				this.layoutSelect.value = p.layoutMode;
				this.renderer.layoutMode = p.layoutMode;
			}
			if (typeof p.nodeColorMode === "string" && this.nodeColorSelect) {
				this.nodeColorSelect.value = p.nodeColorMode;
				this.renderer.styleOptions.nodeColorMode = p.nodeColorMode;
			}
			if (typeof p.edgeColorMode === "string" && this.edgeColorSelect) {
				this.edgeColorSelect.value = p.edgeColorMode;
				this.renderer.styleOptions.edgeColorMode = p.edgeColorMode;
			}
			if (typeof p.dragNodes === "boolean" && this.dragNodesCheckbox) {
				this.dragNodesCheckbox.checked = p.dragNodes;
				this.renderer.setDragNodesEnabled(p.dragNodes);
			}
			if (typeof p.hideIsolated === "boolean" && this.hideIsolatedCheckbox) {
				this.hideIsolatedCheckbox.checked = p.hideIsolated;
			}
			if (typeof p.isolateSelection === "boolean" && this.isolateSelectionCheckbox) {
				this.isolateSelectionCheckbox.checked = p.isolateSelection;
			}
			if (Number.isFinite(p.spacingScale) && this.spacingRange) {
				this.spacingRange.value = String(logValueToSlider(p.spacingScale, DEFAULT_PHYSICS_CONFIG.spacingMin, DEFAULT_PHYSICS_CONFIG.spacingMax));
				this.renderer.styleOptions.spacingScale = p.spacingScale;
			}
			if (Number.isFinite(p.nodeScale) && this.nodeSizeRange) {
				this.nodeSizeRange.value = String(p.nodeScale);
				this.renderer.styleOptions.nodeScale = p.nodeScale;
			}
			if (Number.isFinite(p.edgeAlpha) && this.edgeAlphaRange) {
				this.edgeAlphaRange.value = String(p.edgeAlpha);
				this.renderer.styleOptions.edgeAlpha = p.edgeAlpha;
			}
			if (typeof p.showLabels === "boolean" && this.showLabelsCheckbox) {
				this.showLabelsCheckbox.checked = p.showLabels;
				this.renderer.styleOptions.showLabels = p.showLabels;
			}
			if (typeof p.showClusters === "boolean" && this.showClustersCheckbox) {
				this.showClustersCheckbox.checked = p.showClusters;
				this.renderer.styleOptions.showClusters = p.showClusters;
			}
			if (typeof p.showArrows === "boolean" && this.showArrowsCheckbox) {
				this.showArrowsCheckbox.checked = p.showArrows;
				this.renderer.styleOptions.showArrows = p.showArrows;
			}
			if (typeof p.focusEdgesOnly === "boolean" && this.edgesFocusOnlyCheckbox) {
				this.edgesFocusOnlyCheckbox.checked = p.focusEdgesOnly;
				this.renderer.styleOptions.focusEdgesOnly = p.focusEdgesOnly;
			}
			if (typeof p.livePhysics === "boolean" && this.livePhysicsCheckbox) {
				this.livePhysicsCheckbox.checked = p.livePhysics;
				this.renderer.setLivePhysicsEnabled(p.livePhysics);
			}
			if (Number.isFinite(p.repulsionScale) && this.repulsionRange) {
				this.repulsionRange.value = String(logValueToSlider(p.repulsionScale, DEFAULT_PHYSICS_CONFIG.repulsionMin, DEFAULT_PHYSICS_CONFIG.repulsionMax));
				this.renderer.physicsOptions.repulsionScale = p.repulsionScale;
			}
			if (Number.isFinite(p.springScale) && this.springRange) {
				this.springRange.value = String(logValueToSlider(p.springScale, DEFAULT_PHYSICS_CONFIG.springMin, DEFAULT_PHYSICS_CONFIG.springMax));
				this.renderer.physicsOptions.springScale = p.springScale;
			}
			if (Number.isFinite(p.damping) && this.dampingRange) {
				this.dampingRange.value = String(dampingToSlider(p.damping));
				this.renderer.physicsOptions.damping = p.damping;
			}
			if (Number.isFinite(p.gravityScale) && this.gravityRange) {
				this.gravityRange.value = String(powerValueToSlider(p.gravityScale, DEFAULT_PHYSICS_CONFIG.gravityMin, DEFAULT_PHYSICS_CONFIG.gravityMax));
				this.renderer.physicsOptions.gravityScale = p.gravityScale;
			}
			if (Number.isFinite(p.zoom) && p.zoom > 0.085 && Number.isFinite(p.panX) && Number.isFinite(p.panY)) {
				this.pendingCameraRestore = { zoom: p.zoom, panX: p.panX, panY: p.panY };
			}
		} catch {}
	}

	savePreferences() {
		try {
			const hasValidViewport = this.renderer.width > 10 && this.renderer.height > 10;
			const payload = {
				searchQuery: this.searchQuery,
				languageFilter: this.languageFilter,
				categoryFilter: this.categoryFilter,
				selectedPath: this.selectedPath,
				layoutMode: this.layoutSelect ? this.layoutSelect.value : "force",
				nodeColorMode: this.nodeColorSelect ? this.nodeColorSelect.value : "depth",
				edgeColorMode: this.edgeColorSelect ? this.edgeColorSelect.value : "source",
				dragNodes: this.dragNodesCheckbox ? this.dragNodesCheckbox.checked : false,
				hideIsolated: this.hideIsolatedCheckbox ? this.hideIsolatedCheckbox.checked : false,
				isolateSelection: this.isolateSelectionCheckbox ? this.isolateSelectionCheckbox.checked : true,
				spacingScale: this.spacingRange ? sliderToLogValue(this.spacingRange.value, DEFAULT_PHYSICS_CONFIG.spacingMin, DEFAULT_PHYSICS_CONFIG.spacingMax) : DEFAULT_PHYSICS_CONFIG.spacingScale,
				nodeScale: this.nodeSizeRange ? Number(this.nodeSizeRange.value) : DEFAULT_PHYSICS_CONFIG.nodeScale,
				edgeAlpha: this.edgeAlphaRange ? Number(this.edgeAlphaRange.value) : DEFAULT_PHYSICS_CONFIG.edgeAlpha,
				showLabels: this.showLabelsCheckbox ? this.showLabelsCheckbox.checked : true,
				showClusters: this.showClustersCheckbox ? this.showClustersCheckbox.checked : true,
				showArrows: this.showArrowsCheckbox ? this.showArrowsCheckbox.checked : true,
				focusEdgesOnly: this.edgesFocusOnlyCheckbox ? this.edgesFocusOnlyCheckbox.checked : false,
				livePhysics: this.livePhysicsCheckbox ? this.livePhysicsCheckbox.checked : true,
				repulsionScale: this.repulsionRange ? sliderToLogValue(this.repulsionRange.value, DEFAULT_PHYSICS_CONFIG.repulsionMin, DEFAULT_PHYSICS_CONFIG.repulsionMax) : DEFAULT_PHYSICS_CONFIG.repulsionScale,
				springScale: this.springRange ? sliderToLogValue(this.springRange.value, DEFAULT_PHYSICS_CONFIG.springMin, DEFAULT_PHYSICS_CONFIG.springMax) : DEFAULT_PHYSICS_CONFIG.springScale,
				damping: this.dampingRange ? sliderToDamping(this.dampingRange.value) : DEFAULT_PHYSICS_CONFIG.damping,
				gravityScale: this.gravityRange ? sliderToPowerValue(this.gravityRange.value, DEFAULT_PHYSICS_CONFIG.gravityMin, DEFAULT_PHYSICS_CONFIG.gravityMax) : DEFAULT_PHYSICS_CONFIG.gravityScale,
				zoom: hasValidViewport ? this.renderer.zoom : null,
				panX: hasValidViewport ? this.renderer.panX : null,
				panY: hasValidViewport ? this.renderer.panY : null
			};
			localStorage.setItem(DEPS_PREFS_KEY, JSON.stringify(payload));
		} catch {}
	}

	renderLegend() {
		if (!this.legendItemsEl) {
			return;
		}
		const model = this.renderer.getLegendModel();
		const frag = document.createDocumentFragment();

		const appendItem = (entry) => {
			const item = document.createElement("span");
			item.className = "legend-item";
			const swatch = document.createElement("span");
			if (entry.kind === "edge") {
				swatch.className = "swatch swatch-line";
				swatch.style.backgroundColor = entry.color;
			} else if (entry.kind === "selected") {
				swatch.className = "swatch swatch-ring";
				swatch.style.backgroundColor = entry.color;
				swatch.style.borderColor = entry.color;
			} else if (entry.kind === "cycle") {
				swatch.className = "swatch swatch-cycle";
				swatch.style.backgroundColor = "transparent";
				swatch.style.borderColor = entry.color;
			} else {
				swatch.className = "swatch";
				swatch.style.backgroundColor = entry.color;
				swatch.style.borderColor = entry.color;
			}
			item.appendChild(swatch);
			item.appendChild(document.createTextNode(entry.label));
			frag.appendChild(item);
		};

		for (const entry of model.nodeItems) {
			appendItem(entry);
		}
		if (model.edgeItems.length > 0) {
			const sep = document.createElement("span");
			sep.className = "legend-sep";
			frag.appendChild(sep);
			for (const entry of model.edgeItems) {
				appendItem(entry);
			}
		}
		this.legendItemsEl.replaceChildren(frag);
	}

	setTheme(isDark) {
		this.renderer.setTheme(isDark);
		this.renderLegend();
	}

	resetDefaults() {
		try {
			localStorage.removeItem(DEPS_PREFS_KEY);
		} catch {}
		this.searchQuery = "";
		this.languageFilter = "";
		this.categoryFilter = "";
		if (this.searchInput) { this.searchInput.value = ""; }
		if (this.langSelect) { this.langSelect.value = ""; }
		if (this.catSelect) { this.catSelect.value = ""; }
		if (this.layoutSelect) {
			this.layoutSelect.value = "force";
			this.renderer.layoutMode = "force";
		}
		if (this.nodeColorSelect) {
			this.nodeColorSelect.value = "depth";
			this.renderer.styleOptions.nodeColorMode = "depth";
		}
		if (this.edgeColorSelect) {
			this.edgeColorSelect.value = "source";
			this.renderer.styleOptions.edgeColorMode = "source";
		}
		if (this.dragNodesCheckbox) {
			this.dragNodesCheckbox.checked = false;
			this.renderer.setDragNodesEnabled(false);
		}
		if (this.hideIsolatedCheckbox) { this.hideIsolatedCheckbox.checked = false; }
		if (this.isolateSelectionCheckbox) { this.isolateSelectionCheckbox.checked = true; }
		if (this.showLabelsCheckbox) {
			this.showLabelsCheckbox.checked = true;
			this.renderer.styleOptions.showLabels = true;
		}
		if (this.showClustersCheckbox) {
			this.showClustersCheckbox.checked = true;
			this.renderer.styleOptions.showClusters = true;
		}
		if (this.showArrowsCheckbox) {
			this.showArrowsCheckbox.checked = true;
			this.renderer.styleOptions.showArrows = true;
		}
		if (this.edgesFocusOnlyCheckbox) {
			this.edgesFocusOnlyCheckbox.checked = false;
			this.renderer.styleOptions.focusEdgesOnly = false;
		}
		if (this.livePhysicsCheckbox) {
			this.livePhysicsCheckbox.checked = true;
			this.renderer.setLivePhysicsEnabled(true);
		}
		this.renderer.styleOptions.spacingScale = DEFAULT_PHYSICS_CONFIG.spacingScale;
		this.renderer.styleOptions.nodeScale = DEFAULT_PHYSICS_CONFIG.nodeScale;
		this.renderer.styleOptions.edgeAlpha = DEFAULT_PHYSICS_CONFIG.edgeAlpha;
		this.renderer.physicsOptions.repulsionScale = DEFAULT_PHYSICS_CONFIG.repulsionScale;
		this.renderer.physicsOptions.springScale = DEFAULT_PHYSICS_CONFIG.springScale;
		this.renderer.physicsOptions.damping = DEFAULT_PHYSICS_CONFIG.damping;
		this.renderer.physicsOptions.gravityScale = DEFAULT_PHYSICS_CONFIG.gravityScale;
		this.initControlDefaults();
		this.updateSliderLabels();
		this.applyFilters();
		this.renderer.fitToScreen();
		this.renderLegend();
		this.savePreferences();
	}

	exportPng() {
		const glCanvas = this.renderer.glCanvas;
		const labelCanvas = this.renderer.labelCanvas;
		if (!glCanvas || !labelCanvas || glCanvas.width <= 0 || glCanvas.height <= 0) {
			return;
		}
		this.renderer.render();
		const outCanvas = document.createElement("canvas");
		outCanvas.width = glCanvas.width;
		outCanvas.height = glCanvas.height;
		const ctx = outCanvas.getContext("2d");
		if (!ctx) {
			return;
		}
		ctx.fillStyle = this.renderer.isDark ? "#0d0f12" : "#ffffff";
		ctx.fillRect(0, 0, outCanvas.width, outCanvas.height);
		ctx.drawImage(glCanvas, 0, 0);
		ctx.drawImage(labelCanvas, 0, 0);
		outCanvas.toBlob((blob) => {
			if (!blob) {
				return;
			}
			const url = URL.createObjectURL(blob);
			const a = document.createElement("a");
			a.href = url;
			a.download = "dependency-graph.png";
			document.body.appendChild(a);
			a.click();
			a.remove();
			URL.revokeObjectURL(url);
		}, "image/png");
	}

	bindControls() {
		if (this.searchInput) {
			this.searchInput.addEventListener("input", () => {
				this.setSearchQuery(this.searchInput.value);
			});
		}
		this.langSelect.addEventListener("change", () => {
			this.languageFilter = this.langSelect.value;
			this.applyFilters();
			this.savePreferences();
		});
		this.catSelect.addEventListener("change", () => {
			this.categoryFilter = this.catSelect.value;
			this.applyFilters();
			this.savePreferences();
		});
		this.layoutSelect.addEventListener("change", () => {
			this.renderer.setLayoutMode(this.layoutSelect.value);
			this.savePreferences();
		});
		if (this.nodeColorSelect) {
			this.nodeColorSelect.addEventListener("change", () => {
				this.renderer.setStyleOptions({ nodeColorMode: this.nodeColorSelect.value }, false);
				this.renderLegend();
				this.savePreferences();
			});
		}
		if (this.edgeColorSelect) {
			this.edgeColorSelect.addEventListener("change", () => {
				this.renderer.setStyleOptions({ edgeColorMode: this.edgeColorSelect.value }, false);
				this.renderLegend();
				this.savePreferences();
			});
		}
		this.dragNodesCheckbox.addEventListener("change", () => {
			this.renderer.setDragNodesEnabled(this.dragNodesCheckbox.checked);
			this.savePreferences();
		});
		this.hideIsolatedCheckbox.addEventListener("change", () => {
			this.applyFilters();
			this.savePreferences();
		});
		this.isolateSelectionCheckbox.addEventListener("change", () => {
			this.applyFilters();
			this.savePreferences();
		});
		this.spacingRange.addEventListener("input", () => {
			this.renderer.setStyleOptions({ spacingScale: sliderToLogValue(this.spacingRange.value, DEFAULT_PHYSICS_CONFIG.spacingMin, DEFAULT_PHYSICS_CONFIG.spacingMax) }, true);
			this.updateSliderLabels();
			this.savePreferences();
		});
		this.nodeSizeRange.addEventListener("input", () => {
			this.renderer.setStyleOptions({ nodeScale: Number(this.nodeSizeRange.value) }, false);
			this.updateSliderLabels();
			this.savePreferences();
		});
		this.edgeAlphaRange.addEventListener("input", () => {
			this.renderer.setStyleOptions({ edgeAlpha: Number(this.edgeAlphaRange.value) }, false);
			this.updateSliderLabels();
			this.savePreferences();
		});
		this.showLabelsCheckbox.addEventListener("change", () => {
			this.renderer.setStyleOptions({ showLabels: this.showLabelsCheckbox.checked }, false);
			this.savePreferences();
		});
		this.showClustersCheckbox.addEventListener("change", () => {
			this.renderer.setStyleOptions({ showClusters: this.showClustersCheckbox.checked }, false);
			this.savePreferences();
		});
		this.showArrowsCheckbox.addEventListener("change", () => {
			this.renderer.setStyleOptions({ showArrows: this.showArrowsCheckbox.checked }, false);
			this.savePreferences();
		});
		this.edgesFocusOnlyCheckbox.addEventListener("change", () => {
			this.renderer.setStyleOptions({ focusEdgesOnly: this.edgesFocusOnlyCheckbox.checked }, false);
			this.savePreferences();
		});
		this.zoomOutBtn.addEventListener("click", () => {
			this.renderer.zoomByFactor(0.8);
		});
		this.zoomInBtn.addEventListener("click", () => {
			this.renderer.zoomByFactor(1.25);
		});
		this.resetBtn.addEventListener("click", () => {
			this.renderer.fitToScreen();
		});
		if (this.rerunPhysicsBtn) {
			this.rerunPhysicsBtn.addEventListener("click", () => {
				this.renderer.relaunchPhysics();
			});
		}
		if (this.resetDefaultsBtn) {
			this.resetDefaultsBtn.addEventListener("click", () => {
				this.resetDefaults();
			});
		}
		if (this.exportPngBtn) {
			this.exportPngBtn.addEventListener("click", () => {
				this.exportPng();
			});
		}
		if (this.livePhysicsCheckbox) {
			this.livePhysicsCheckbox.addEventListener("change", () => {
				this.renderer.setLivePhysicsEnabled(this.livePhysicsCheckbox.checked);
				this.savePreferences();
			});
		}
		if (this.repulsionRange) {
			this.repulsionRange.addEventListener("input", () => {
				this.renderer.setPhysicsOptions({ repulsionScale: sliderToLogValue(this.repulsionRange.value, DEFAULT_PHYSICS_CONFIG.repulsionMin, DEFAULT_PHYSICS_CONFIG.repulsionMax) });
				this.updateSliderLabels();
				this.savePreferences();
			});
		}
		if (this.springRange) {
			this.springRange.addEventListener("input", () => {
				this.renderer.setPhysicsOptions({ springScale: sliderToLogValue(this.springRange.value, DEFAULT_PHYSICS_CONFIG.springMin, DEFAULT_PHYSICS_CONFIG.springMax) });
				this.updateSliderLabels();
				this.savePreferences();
			});
		}
		if (this.dampingRange) {
			this.dampingRange.addEventListener("input", () => {
				this.renderer.setPhysicsOptions({ damping: sliderToDamping(this.dampingRange.value) });
				this.updateSliderLabels();
				this.savePreferences();
			});
		}
		if (this.gravityRange) {
			this.gravityRange.addEventListener("input", () => {
				this.renderer.setPhysicsOptions({ gravityScale: sliderToPowerValue(this.gravityRange.value, DEFAULT_PHYSICS_CONFIG.gravityMin, DEFAULT_PHYSICS_CONFIG.gravityMax) });
				this.updateSliderLabels();
				this.savePreferences();
			});
		}
		if (this.controlsToggleBtn && this.viewDeps) {
			this.controlsToggleBtn.addEventListener("click", () => {
				this.viewDeps.classList.toggle("is-controls-open");
				this.renderer.resize();
			});
		}
		this.overviewBtn.addEventListener("click", () => {
			if (this.isolateSelectionCheckbox && this.isolateSelectionCheckbox.checked) {
				this.isolateSelectionCheckbox.checked = false;
				this.applyFilters();
			}
			if (this.inspectorPanel && this.inspectorPanel.classList.contains("is-collapsed")) {
				const btn = this.inspectorPanel.querySelector(".panel-collapse-btn");
				if (btn) {
					btn.click();
				}
			}
			this.selectFile(null, false);
			if (this.inspectorPanel) {
				this.inspectorPanel.scrollTop = 0;
				if (window.innerWidth <= 960) {
					this.inspectorPanel.classList.add("is-open");
					if (this.drawerBackdrop) {
						this.drawerBackdrop.hidden = false;
					}
				}
			}
		});
	}

	updateTooltip(path, sx, sy) {
		if (!path || !this.data || !this.data.files || !this.data.files[path]) {
			this.tooltipEl.hidden = true;
			return;
		}
		const f = this.data.files[path];
		this.tooltipEl.hidden = false;
		this.tooltipEl.innerHTML = `${escapeHtml(f.relativePath)}<br>${escapeHtml(f.language)} | ${f.lines} lines | deps: ${f.dependencyCount} | refs: ${f.dependentCount}`;
		const stageRect = this.tooltipEl.parentElement.getBoundingClientRect();
		const left = Math.min(stageRect.width - 220, sx + 14);
		const top = Math.min(stageRect.height - 60, sy + 14);
		this.tooltipEl.style.left = `${Math.max(8, left)}px`;
		this.tooltipEl.style.top = `${Math.max(8, top)}px`;
	}

	async load(jsonPath = "docs/dependencies.json") {
		if (this.loaded) {
			this.renderer.resize();
			return this.data;
		}
		if (this.loadingPromise) {
			return this.loadingPromise;
		}
		this.loadingPromise = (async () => {
			if (this.loadingOverlay) {
				this.loadingOverlay.hidden = false;
			}
			try {
				this.data = await fetchJsonFile(jsonPath);
				this.loaded = true;
				this.statusBanner.hidden = true;
				const git = this.data && this.data.metadata && this.data.metadata.git;
				if (git) {
					if (git.remoteUrl) {
						const m = String(git.remoteUrl).match(/github\.com[:/]([^/]+)\/([^/.\s]+)/i);
						if (m) {
							this.repoBaseUrl = `https://github.com/${m[1]}/${m[2].replace(/\.git$/i, "")}`;
						}
					}
					if (git.branch && git.branch !== "HEAD") {
						this.repoBranch = git.branch;
					}
				}
				this.populateFilters();
				this.updateHeaderStats();
				this.renderer.resize();
				this.applyFilters();
				if (this.pendingCameraRestore && this.renderer.width > 10 && this.renderer.height > 10) {
					this.renderer.zoom = this.pendingCameraRestore.zoom;
					this.renderer.panX = this.pendingCameraRestore.panX;
					this.renderer.panY = this.pendingCameraRestore.panY;
					this.pendingCameraRestore = null;
					if (this.zoomReadoutEl) {
						this.zoomReadoutEl.textContent = `${Math.round(this.renderer.zoom * 100)}%`;
					}
					this.renderer.render();
				} else {
					this.pendingCameraRestore = null;
					this.renderer.fitToScreen();
				}
				this.renderLegend();
				return this.data;
			} catch (err) {
				const netStatus = navigator.onLine ? "Online" : "Offline";
				this.statusBanner.hidden = false;
				this.statusBanner.innerHTML = `<div class="load-error-title">Unable to load ${escapeHtml(jsonPath)}</div><div class="load-error-details">Error: ${escapeHtml(err.message)} | Network: ${netStatus}<br>Run scripts/DEPENDENCIES.bat to generate this file if missing.</div><div class="load-error-actions"><button type="button" id="deps-retry-btn" class="btn-secondary btn-sm">Retry</button></div>`;
				const retryBtn = document.getElementById("deps-retry-btn");
				if (retryBtn) {
					retryBtn.addEventListener("click", () => {
						this.loaded = false;
						this.load(jsonPath);
					});
				}
				this.inspectorTitle.textContent = "Load Failed";
				this.inspectorBody.innerHTML = `<div class="load-error-panel"><div class="load-error-title">Diagnostics</div><div class="load-error-details">Target: ${escapeHtml(jsonPath)}<br>Error: ${escapeHtml(err.message)}<br>Network: ${netStatus}</div></div>`;
				return null;
			} finally {
				this.loadingPromise = null;
				if (this.loadingOverlay) {
					this.loadingOverlay.hidden = true;
				}
			}
		})();
		return this.loadingPromise;
	}

	setSearchQuery(query) {
		this.searchQuery = String(query || "").trim().toLowerCase();
		this.savePreferences();
		if (this.loaded) {
			this.applyFilters();
		}
	}

	populateFilters() {
		const files = this.data.files || {};
		const langs = new Set();
		const cats = new Set();
		for (const key of Object.keys(files)) {
			if (files[key].language) { langs.add(files[key].language); }
			if (files[key].category) { cats.add(files[key].category); }
		}

		const langFrag = document.createDocumentFragment();
		const allLangOpt = document.createElement("option");
		allLangOpt.value = "";
		allLangOpt.textContent = "All languages";
		langFrag.appendChild(allLangOpt);
		for (const l of Array.from(langs).sort()) {
			const opt = document.createElement("option");
			opt.value = l;
			opt.textContent = l;
			langFrag.appendChild(opt);
		}
		this.langSelect.replaceChildren(langFrag);

		const catFrag = document.createDocumentFragment();
		const allCatOpt = document.createElement("option");
		allCatOpt.value = "";
		allCatOpt.textContent = "All categories";
		catFrag.appendChild(allCatOpt);
		for (const c of Array.from(cats).sort()) {
			const opt = document.createElement("option");
			opt.value = c;
			opt.textContent = c;
			catFrag.appendChild(opt);
		}
		this.catSelect.replaceChildren(catFrag);
		this.langSelect.value = this.languageFilter;
		this.catSelect.value = this.categoryFilter;
	}

	updateHeaderStats() {
		const meta = this.data.metadata || {};
		const stats = meta.scanStats || {};
		this.versionMeta.textContent = `JSON v${meta.version || 1}`;
		this.toolbarStats.textContent = `${stats.totalFiles || 0} files | ${stats.totalInternalEdges || 0} edges | ${stats.totalLines || 0} lines`;
	}

	applyFilters() {
		if (!this.data || !this.data.files) {
			return;
		}
		const files = this.data.files;
		const hideIsolated = this.hideIsolatedCheckbox && this.hideIsolatedCheckbox.checked;
		const isolateSelection = this.isolateSelectionCheckbox && this.isolateSelectionCheckbox.checked;

		let neighborhoodSet = null;
		if (isolateSelection && this.selectedPath && files[this.selectedPath]) {
			const sel = files[this.selectedPath];
			neighborhoodSet = new Set([this.selectedPath, ...(sel.dependencies || []), ...(sel.includedBy || [])]);
		}

		const visibleSet = new Set();
		for (const path of Object.keys(files)) {
			const f = files[path];
			if (this.languageFilter && f.language !== this.languageFilter) {
				continue;
			}
			if (this.categoryFilter && f.category !== this.categoryFilter) {
				continue;
			}
			if (hideIsolated && (f.dependencyCount || 0) === 0 && (f.dependentCount || 0) === 0) {
				continue;
			}
			if (neighborhoodSet && !neighborhoodSet.has(path)) {
				continue;
			}
			if (this.searchQuery && !path.toLowerCase().includes(this.searchQuery)) {
				continue;
			}
			visibleSet.add(path);
		}

		this.renderer.setData(files, visibleSet);
		this.renderTree(visibleSet);
		if (this.selectedPath && visibleSet.has(this.selectedPath)) {
			this.renderer.setSelectedNode(this.selectedPath);
			this.renderFileInspector(files[this.selectedPath]);
		} else {
			this.selectedPath = null;
			this.renderOverview();
		}
		this.renderLegend();
	}

	renderTree(visibleSet) {
		this.treeContainer.innerHTML = "";
		if (!this.data || !this.data.tree) {
			return;
		}
		const el = this.buildTreeNodeElement(this.data.tree, visibleSet, 0);
		if (el) {
			this.treeContainer.appendChild(el);
		}
	}

	buildTreeNodeElement(node, visibleSet, depth) {
		if (node.type === "file") {
			if (!visibleSet.has(node.path)) {
				return null;
			}
			const btn = document.createElement("button");
			btn.type = "button";
			btn.className = "tree-file-btn";
			if (node.path === this.selectedPath) {
				btn.classList.add("is-selected");
			}
			btn.dataset.path = node.path;
			btn.innerHTML = `<span>${escapeHtml(node.name)}</span><span class="tree-meta">${node.dependencyCount || 0}</span>`;
			btn.addEventListener("click", () => {
				this.selectFile(node.path, true);
				if (window.innerWidth <= 960 && this.depsSidebar && this.depsSidebar.classList.contains("is-open")) {
					this.depsSidebar.classList.remove("is-open");
					if (this.drawerBackdrop) {
						this.drawerBackdrop.hidden = true;
					}
				}
			});
			return btn;
		}

		const sortedChildren = (node.children || []).slice().sort((a, b) => {
			const aIsDir = a.type === "directory" ? 0 : 1;
			const bIsDir = b.type === "directory" ? 0 : 1;
			if (aIsDir !== bIsDir) {
				return aIsDir - bIsDir;
			}
			return String(a.name || "").localeCompare(String(b.name || ""), undefined, { sensitivity: "base" });
		});
		const childrenEls = [];
		for (const child of sortedChildren) {
			const childEl = this.buildTreeNodeElement(child, visibleSet, depth + 1);
			if (childEl) {
				childrenEls.push(childEl);
			}
		}
		if (childrenEls.length === 0) {
			return null;
		}

		const wrapper = document.createElement("div");
		const header = document.createElement("button");
		header.type = "button";
		header.className = "tree-dir-header";
		const fileCount = node.stats ? node.stats.totalFiles : childrenEls.length;
		header.innerHTML = `<span>${escapeHtml(node.name)}/</span><span class="tree-meta">${fileCount}</span>`;

		const childContainer = document.createElement("div");
		childContainer.className = "tree-children";
		if (depth > 1 && !this.searchQuery && !this.languageFilter && !this.categoryFilter) {
			childContainer.hidden = true;
		}
		for (const c of childrenEls) {
			childContainer.appendChild(c);
		}

		header.addEventListener("click", () => {
			childContainer.hidden = !childContainer.hidden;
		});

		wrapper.appendChild(header);
		wrapper.appendChild(childContainer);
		return wrapper;
	}

	resetToInitialView() {
		if (this.loaded) {
			this.selectFile(null, false);
			this.renderer.fitToScreen();
			if (this.inspectorPanel) {
				this.inspectorPanel.scrollTop = 0;
			}
		}
	}

	selectFile(path, shouldFocus = true) {
		this.selectedPath = path;

		if (this.isolateSelectionCheckbox && this.isolateSelectionCheckbox.checked) {
			this.applyFilters();
		}

		this.renderer.setSelectedNode(path);
		if (path && shouldFocus) {
			this.renderer.focusNode(path);
		}

		const buttons = this.treeContainer.querySelectorAll(".tree-file-btn");
		for (const btn of buttons) {
			btn.classList.toggle("is-selected", btn.dataset.path === path);
		}

		if (this.inspectorToggleBtn) {
			this.inspectorToggleBtn.textContent = path ? "Inspector (1)" : "Inspector";
		}
		if (path && this.data && this.data.files && this.data.files[path]) {
			this.renderFileInspector(this.data.files[path]);
		} else {
			this.renderOverview();
		}

		this.savePreferences();
		if (this.onSelectCallback) {
			this.onSelectCallback(path);
		}
	}

	renderOverview() {
		if (!this.data) {
			return;
		}
		const meta = this.data.metadata || {};
		const stats = meta.scanStats || {};
		const summary = this.data.summary || {};
		const git = meta.git || {};
		const cmakeProj = meta.cmakeProject || {};

		this.inspectorTitle.textContent = "Project Overview";

		let html = '<table class="kv-table">';
		html += `<tr><th>Project</th><td>${escapeHtml(meta.projectName || "-")}</td></tr>`;
		html += `<tr><th>Project Version</th><td>${escapeHtml(meta.projectVersion || "-")}</td></tr>`;
		html += `<tr><th>JSON Version</th><td>v${escapeHtml(String(meta.version || 1))} (schema ${escapeHtml(meta.schemaVersion || "-")})</td></tr>`;
		html += `<tr><th>Generated UTC</th><td>${escapeHtml((meta.generatedAtUtc || "-").slice(0, 19).replace("T", " "))}</td></tr>`;
		html += `<tr><th>Total Files</th><td>${stats.totalFiles || 0} (cached ${stats.cachedFiles || 0})</td></tr>`;
		html += `<tr><th>Lines</th><td>${stats.totalLines || 0} (code ${stats.totalCodeLines || 0}, comments ${stats.totalCommentLines || 0})</td></tr>`;
		html += `<tr><th>Characters / Words</th><td>${stats.totalCharacters || 0} / ${stats.totalWords || 0}</td></tr>`;
		html += `<tr><th>Total Size</th><td>${stats.totalSizeMB || 0} MB (${stats.totalSizeKB || 0} KB)</td></tr>`;
		html += `<tr><th>Internal Edges</th><td>${stats.totalInternalEdges || 0} (max depth ${stats.maxDependencyDepth || 0})</td></tr>`;
		html += `<tr><th>CMake / C++</th><td>${escapeHtml(cmakeProj.cmakeMinimumVersion || "-")} / C++${escapeHtml(cmakeProj.cxxStandard || "-")}</td></tr>`;
		html += `<tr><th>Git</th><td>${escapeHtml(git.branch || "-")} @ ${escapeHtml(git.shortCommit || "-")}${git.isDirty ? " (dirty)" : ""}</td></tr>`;
		html += `<tr><th>Cycles</th><td>${(summary.circularDependencies || []).length}</td></tr>`;
		html += "</table>";

		if (summary.byLanguage) {
			html += '<div class="inspector-section"><div class="inspector-section-title">By Language</div><table class="kv-table">';
			for (const [lang, info] of Object.entries(summary.byLanguage)) {
				html += `<tr><th>${escapeHtml(lang)}</th><td>${info.files} files | ${info.lines} lines</td></tr>`;
			}
			html += "</table></div>";
		}

		if (summary.topMostIncluded && summary.topMostIncluded.length > 0) {
			html += '<div class="inspector-section"><div class="inspector-section-title">Most Included Files</div><ul class="link-list">';
			for (const item of summary.topMostIncluded) {
				html += `<li><button type="button" class="node-jump-btn" data-target="${escapeHtml(item.path)}">${escapeHtml(item.path)}</button> <span class="tree-meta">(${item.dependentCount})</span></li>`;
			}
			html += "</ul></div>";
		}

		if (summary.topLargestFiles && summary.topLargestFiles.length > 0) {
			html += '<div class="inspector-section"><div class="inspector-section-title">Largest Files</div><ul class="link-list">';
			for (const item of summary.topLargestFiles) {
				html += `<li><button type="button" class="node-jump-btn" data-target="${escapeHtml(item.path)}">${escapeHtml(item.path)}</button> <span class="tree-meta">(${item.lines} lines)</span></li>`;
			}
			html += "</ul></div>";
		}

		if (summary.circularDependencies && summary.circularDependencies.length > 0) {
			html += `<div class="inspector-section"><div class="inspector-section-title">Circular Dependencies (${summary.circularDependencies.length})</div><ul class="link-list">`;
			for (const cycle of summary.circularDependencies) {
				const first = cycle[0];
				html += `<li><button type="button" class="node-jump-btn" data-target="${escapeHtml(first)}">${escapeHtml(cycle.join(" -> "))}</button></li>`;
			}
			html += "</ul></div>";
		}

		const extEntries = Object.entries(summary.externalLibraries || {});
		if (extEntries.length > 0) {
			html += `<div class="inspector-section"><div class="inspector-section-title">External Libraries (${extEntries.length})</div><table class="kv-table">`;
			for (const [lib, info] of extEntries) {
				const firstUser = info.usedBy && info.usedBy.length > 0 ? info.usedBy[0] : "";
				html += `<tr><th>${escapeHtml(lib)}</th><td>${firstUser ? `<button type="button" class="node-jump-btn" data-target="${escapeHtml(firstUser)}">${info.usageCount} files</button>` : `${info.usageCount} files`}</td></tr>`;
			}
			html += "</table></div>";
		}

		if (summary.cmakeTargets && summary.cmakeTargets.length > 0) {
			html += `<div class="inspector-section"><div class="inspector-section-title">CMake Targets (${summary.cmakeTargets.length})</div><table class="kv-table">`;
			for (const t of summary.cmakeTargets) {
				html += `<tr><th><button type="button" class="node-jump-btn" data-target="${escapeHtml(t.file)}">${escapeHtml(t.name)}</button></th><td>${escapeHtml(t.type)}</td></tr>`;
			}
			html += "</table></div>";
		}

		this.inspectorBody.innerHTML = html;
		this.bindInspectorJumps();
	}

	bindInspectorJumps() {
		const jumpButtons = this.inspectorBody.querySelectorAll(".node-jump-btn");
		for (const btn of jumpButtons) {
			btn.addEventListener("click", () => {
				this.selectFile(btn.dataset.target, true);
			});
		}
	}

	renderFileInspector(file) {
		this.inspectorTitle.textContent = file.name;
		const encodedPath = String(file.relativePath || "").split("/").map(encodeURIComponent).join("/");
		const githubFileUrl = `${this.repoBaseUrl}/blob/${encodeURIComponent(this.repoBranch)}/${encodedPath}`;

		let html = '<table class="kv-table">';
		html += `<tr><th>Path</th><td>${escapeHtml(file.relativePath)}</td></tr>`;
		html += `<tr><th>Repository</th><td><a class="inspector-ext-link" href="${escapeHtml(githubFileUrl)}" target="_blank" rel="noopener noreferrer">Open on GitHub</a></td></tr>`;
		html += `<tr><th>Language</th><td>${escapeHtml(file.language)} (${escapeHtml(file.category)})</td></tr>`;
		html += `<tr><th>Size</th><td>${file.sizeBytes} B (${file.sizeKB} KB)</td></tr>`;
		html += `<tr><th>Lines</th><td>${file.lines} (code ${file.codeLines}, comments ${file.commentLines}, blank ${file.blankLines || 0})</td></tr>`;
		html += `<tr><th>Characters / Words</th><td>${file.characters} / ${file.words || 0}</td></tr>`;
		html += `<tr><th>EOL / Pragma Once</th><td>${escapeHtml(file.eol || "-")} / ${file.hasPragmaOnce ? "yes" : "no"}</td></tr>`;
		html += `<tr><th>Defines / Symbols</th><td>${file.defineCount || 0} / ${file.symbolCount || 0}</td></tr>`;
		html += `<tr><th>Depth / Role</th><td>${file.dependencyDepth} (${file.isRoot ? "root" : file.isLeaf ? "leaf" : "internal"}${file.inCycle ? ", cycle" : ""})</td></tr>`;
		html += `<tr><th>Git Status</th><td>${escapeHtml(file.gitStatus || "-")}</td></tr>`;
		html += `<tr><th>SHA-256</th><td>${escapeHtml((file.sha256 || "").slice(0, 16))}</td></tr>`;
		html += "</table>";

		html += this.renderNodeLinkSection(`Dependencies (${(file.dependencies || []).length})`, file.dependencies || []);
		html += this.renderNodeLinkSection(`Included By (${(file.includedBy || []).length})`, file.includedBy || []);
		html += this.renderNodeLinkSection(`Resolved Shaders (${(file.resolvedShaders || []).length})`, file.resolvedShaders || []);

		const extLibs = file.externalLibraries || [];
		if (extLibs.length > 0) {
			html += '<div class="inspector-section"><div class="inspector-section-title">External Libraries</div><div class="tag-list">';
			for (const lib of extLibs) {
				html += `<span class="tag-item">${escapeHtml(lib)}</span>`;
			}
			html += "</div></div>";
		}

		if (file.cmakeDetails) {
			const cm = file.cmakeDetails;
			if (cm.findPackages && cm.findPackages.length > 0) {
				html += '<div class="inspector-section"><div class="inspector-section-title">CMake find_package</div><div class="tag-list">';
				for (const p of cm.findPackages) {
					html += `<span class="tag-item">${escapeHtml(p)}</span>`;
				}
				html += "</div></div>";
			}
			if (cm.targets && cm.targets.length > 0) {
				html += '<div class="inspector-section"><div class="inspector-section-title">CMake Targets</div><table class="kv-table">';
				for (const t of cm.targets) {
					html += `<tr><th>${escapeHtml(t.name)}</th><td>${escapeHtml(t.type)}</td></tr>`;
				}
				html += "</table></div>";
			}
		}

		const unresolved = (file.includes && file.includes.unresolved) || [];
		if (unresolved.length > 0) {
			html += '<div class="inspector-section"><div class="inspector-section-title">Unresolved Includes</div><div class="tag-list">';
			for (const u of unresolved) {
				html += `<span class="tag-item">${escapeHtml(u)}</span>`;
			}
			html += "</div></div>";
		}

		this.inspectorBody.innerHTML = html;
		this.bindInspectorJumps();
	}

	renderNodeLinkSection(title, items) {
		if (!items || items.length === 0) {
			return "";
		}
		let html = `<div class="inspector-section"><div class="inspector-section-title">${escapeHtml(title)}</div><ul class="link-list">`;
		for (const item of items) {
			html += `<li><button type="button" class="node-jump-btn" data-target="${escapeHtml(item)}">${escapeHtml(item)}</button></li>`;
		}
		html += "</ul></div>";
		return html;
	}
}
