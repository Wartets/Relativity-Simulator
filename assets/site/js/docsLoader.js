import { normalizePath, resolveRelativePath } from "./markdown.js";

const docCache = new Map();
const jsonCache = new Map();
const inFlightText = new Map();
const inFlightJson = new Map();
const DOCS_INDEX_CACHE_KEY = "site-docs-index-v1";
const DOCS_INDEX_TTL_MS = 300000;

export function hasCachedTextFile(path) {
	return docCache.has(normalizePath(path));
}

export function prefetchTextFile(path) {
	const cleanPath = normalizePath(path);
	if (!cleanPath || docCache.has(cleanPath) || inFlightText.has(cleanPath)) {
		return;
	}
	fetchTextFile(cleanPath, 8000).catch(() => {});
}

export async function fetchTextFile(path, timeoutMs = 10000) {
	const cleanPath = normalizePath(path);
	if (docCache.has(cleanPath)) {
		return docCache.get(cleanPath);
	}
	if (inFlightText.has(cleanPath)) {
		return inFlightText.get(cleanPath);
	}
	const promise = (async () => {
		const startMs = performance.now();
		const controller = typeof AbortController !== "undefined" ? new AbortController() : null;
		const timer = controller ? setTimeout(() => controller.abort(), timeoutMs) : null;
		const slowTimer = setTimeout(() => {
			console.error(`[docsLoader] Slow load (>30s) for ${cleanPath}`);
		}, 30000);
		try {
			const response = await fetch(cleanPath, {
				cache: "default",
				signal: controller ? controller.signal : undefined
			});
			if (!response.ok) {
				throw new Error(`HTTP ${response.status} for ${cleanPath}`);
			}
			const text = await response.text();
			const elapsedMs = Math.round(performance.now() - startMs);
			if (elapsedMs >= 30000) {
				console.error(`[docsLoader] Loaded ${cleanPath} in ${elapsedMs}ms (>30s)`);
			} else if (elapsedMs >= 5000) {
				console.warn(`[docsLoader] Slow file ${cleanPath}: ${elapsedMs}ms`);
			}
			docCache.set(cleanPath, text);
			return text;
		} catch (err) {
			if (err && err.name === "AbortError") {
				console.warn(`[docsLoader] Fetch timed out after ${timeoutMs}ms for ${cleanPath}`);
			}
			throw err;
		} finally {
			clearTimeout(slowTimer);
			if (timer !== null) {
				clearTimeout(timer);
			}
			inFlightText.delete(cleanPath);
		}
	})();
	inFlightText.set(cleanPath, promise);
	return promise;
}

export async function fetchJsonFile(path, timeoutMs = 6000) {
	const cleanPath = normalizePath(path);
	if (jsonCache.has(cleanPath)) {
		return jsonCache.get(cleanPath);
	}
	if (inFlightJson.has(cleanPath)) {
		return inFlightJson.get(cleanPath);
	}
	const promise = (async () => {
		const controller = typeof AbortController !== "undefined" ? new AbortController() : null;
		const timer = controller ? setTimeout(() => controller.abort(), timeoutMs) : null;
		try {
			const response = await fetch(cleanPath, {
				cache: "default",
				signal: controller ? controller.signal : undefined
			});
			if (!response.ok) {
				throw new Error(`HTTP ${response.status} while loading ${cleanPath}`);
			}
			const data = await response.json();
			jsonCache.set(cleanPath, data);
			return data;
		} finally {
			if (timer !== null) {
				clearTimeout(timer);
			}
			inFlightJson.delete(cleanPath);
		}
	})();
	inFlightJson.set(cleanPath, promise);
	return promise;
}

function isSupportedDocPath(pathOnly) {
	const lower = String(pathOnly || "").toLowerCase();
	const base = lower.split("/").pop();
	return lower.endsWith(".md") || lower.endsWith(".txt") || base === "license" || base === "licence";
}

function extractMarkdownLinks(markdownText, sourcePath) {
	const results = [];
	const linkRegex = /\[([^\]]+)\]\(([^)\s]+)(?:\s+"[^"]*")?\)/g;
	let match = null;
	while ((match = linkRegex.exec(markdownText)) !== null) {
		const label = match[1].trim();
		const rawTarget = match[2].trim();
		if (/^(?:https?:|mailto:|tel:|#)/i.test(rawTarget)) {
			continue;
		}
		const [pathOnly] = rawTarget.split("#");
		if (!isSupportedDocPath(pathOnly)) {
			continue;
		}
		const resolved = resolveRelativePath(sourcePath, pathOnly);
		if (resolved) {
			results.push({ path: resolved, label });
		}
	}
	return results;
}

function extractFirstHeading(markdownText, fallbackPath) {
	const name = fallbackPath.split("/").pop() || fallbackPath;
	if (/^licen[cs]e(?:\.txt)?$/i.test(name) || fallbackPath.toLowerCase().endsWith(".txt")) {
		const parts = fallbackPath.split("/");
		if (parts.length >= 2) {
			return `${parts[parts.length - 2]} (${name})`;
		}
		return name;
	}
	const match = String(markdownText || "").match(/^\s*#\s+(.+)$/m);
	if (match) {
		return match[1].trim();
	}
	return name.replace(/\.md$/i, "");
}

function classifyDocGroup(path) {
	const lower = path.toLowerCase();
	const base = lower.split("/").pop();
	if (lower === "readme.md") {
		return { group: "Overview", groupOrder: 0, itemOrder: 0 };
	}
	if (base === "contributing.md" || base === "code_of_conduct.md" || base === "license" || base === "licence") {
		const rank = base === "contributing.md" ? 0 : base === "code_of_conduct.md" ? 1 : 2;
		return { group: "Community & Legal", groupOrder: 3, itemOrder: rank };
	}
	if (lower.startsWith("assets/") || lower.endsWith(".txt")) {
		return { group: "Asset Licenses", groupOrder: 4, itemOrder: 0 };
	}
	if (lower.startsWith("docs/")) {
		const dir = path.slice(0, path.lastIndexOf("/"));
		const itemOrder = lower === "docs/index.md" ? 0 : lower === "docs/tree.md" ? 1 : 10;
		return { group: dir, groupOrder: dir === "docs" ? 1 : 2, itemOrder };
	}
	const dir = path.includes("/") ? path.slice(0, path.lastIndexOf("/")) : "Overview";
	return { group: dir, groupOrder: 5, itemOrder: 0 };
}

function sortDiscoveredEntries(discoveredMap) {
	const entries = Array.from(discoveredMap.values());
	entries.sort((a, b) => {
		if (a.groupOrder !== b.groupOrder) {
			return a.groupOrder - b.groupOrder;
		}
		if (a.group !== b.group) {
			return a.group.localeCompare(b.group);
		}
		if (a.itemOrder !== b.itemOrder) {
			return a.itemOrder - b.itemOrder;
		}
		return a.path.localeCompare(b.path);
	});
	return entries;
}

export async function discoverDocumentation(onProgress = null) {
	let cachedList = null;
	try {
		const rawCache = sessionStorage.getItem(DOCS_INDEX_CACHE_KEY);
		if (rawCache) {
			const parsed = JSON.parse(rawCache);
			if (parsed && Array.isArray(parsed.entries) && parsed.entries.length > 0) {
				cachedList = parsed.entries;
				if (onProgress) {
					onProgress(cachedList);
				}
				if (Date.now() - Number(parsed.timestamp || 0) < DOCS_INDEX_TTL_MS) {
					return cachedList;
				}
			}
		}
	} catch {}

	const discovered = new Map();
	const discoveryStart = Date.now();
	const maxDiscoveryMs = 15000;
	const maxBatchSize = 10;
	const slowDiscoveryTimer = setTimeout(() => {
		console.error(`[docsLoader] Documentation discovery exceeded 30s (${discovered.size} files so far)`);
	}, 30000);
	const queue = [
		"README.md",
		"docs/INDEX.md",
		"docs/TREE.md",
		"CONTRIBUTING.md",
		"CODE_OF_CONDUCT.md",
		"LICENSE",
		"assets/fonts/CommitMonoV143/license.txt",
		"assets/textures/sky/eso/LICENCE.txt",
		"assets/textures/sky/ambientcg/LICENCE.txt",
		"assets/textures/solarsystemscope/LICENCE.txt"
	];
	const visited = new Set();

	try {
		while (queue.length > 0 && visited.size < 200) {
			const elapsed = Date.now() - discoveryStart;
			if (elapsed > maxDiscoveryMs) {
				console.warn(`[docsLoader] Discovery time budget (${maxDiscoveryMs}ms) exceeded; stopping with ${discovered.size} files.`);
				break;
			}
			const batch = [];
			while (queue.length > 0 && batch.length < maxBatchSize) {
				const clean = normalizePath(queue.shift());
				if (clean && !visited.has(clean)) {
					visited.add(clean);
					batch.push(clean);
				}
			}
			if (batch.length === 0) {
				continue;
			}

			const remainingMs = Math.max(1500, maxDiscoveryMs - (Date.now() - discoveryStart));
			const perFileTimeout = Math.min(6000, remainingMs);
			const results = await Promise.allSettled(
				batch.map(async (p) => ({ path: p, content: await fetchTextFile(p, perFileTimeout) }))
			);

			let addedInWave = false;
			for (const res of results) {
				if (res.status !== "fulfilled") {
					continue;
				}
				const { path: currentPath, content } = res.value;
				const title = extractFirstHeading(content, currentPath);
				if (!discovered.has(currentPath)) {
					const meta = classifyDocGroup(currentPath);
					discovered.set(currentPath, {
						path: currentPath,
						title,
						group: meta.group,
						groupOrder: meta.groupOrder,
						itemOrder: meta.itemOrder
					});
					addedInWave = true;
				}
				if (currentPath.toLowerCase().endsWith(".md")) {
					const links = extractMarkdownLinks(content, currentPath);
					for (const item of links) {
						if (!visited.has(item.path)) {
							queue.push(item.path);
						}
					}
				}
			}

			if (addedInWave && onProgress) {
				onProgress(sortDiscoveredEntries(discovered));
			}
		}
	} finally {
		clearTimeout(slowDiscoveryTimer);
	}

	const sorted = sortDiscoveredEntries(discovered);
	try {
		sessionStorage.setItem(DOCS_INDEX_CACHE_KEY, JSON.stringify({
			timestamp: Date.now(),
			entries: sorted
		}));
	} catch {}
	return sorted;
}
