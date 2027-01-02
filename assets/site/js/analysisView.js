import { fetchJsonFile, fetchTextFile } from "./docsLoader.js";
import { escapeHtml, normalizePath, resolveRelativePath, slugifyHeading } from "./markdown.js";

function formatNumber(n) {
	return Number(n || 0).toLocaleString("en-US");
}

function formatBytes(bytes) {
	if (!Number.isFinite(bytes) || bytes <= 0) {
		return "0 B";
	}
	if (bytes < 1024) {
		return `${bytes} B`;
	}
	if (bytes < 1048576) {
		return `${(bytes / 1024).toFixed(2)} KB`;
	}
	return `${(bytes / 1048576).toFixed(2)} MB`;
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

function stripMarkdownCodePreservingLines(raw) {
	const lines = String(raw || "").split(/\r?\n/);
	const out = [];
	let inFence = false;
	let fenceChar = "";
	let fenceLen = 0;

	for (let i = 0; i < lines.length; i += 1) {
		const line = lines[i];
		const fenceMatch = line.match(/^\s*(`{3,}|~{3,})/);
		if (fenceMatch) {
			const ch = fenceMatch[1][0];
			const len = fenceMatch[1].length;
			if (!inFence) {
				inFence = true;
				fenceChar = ch;
				fenceLen = len;
				out.push("");
				continue;
			}
			if (ch === fenceChar && len >= fenceLen && /^\s*(`+|~+)\s*$/.test(line)) {
				inFence = false;
				out.push("");
				continue;
			}
		}
		if (inFence) {
			out.push("");
		} else {
			out.push(line.replace(/`[^`]*`/g, (m) => " ".repeat(m.length)));
		}
	}
	return out;
}

function extractDocumentAuditData(rawMarkdown, docPath) {
	const lines = String(rawMarkdown || "").split(/\r?\n/);
	const cleanLines = stripMarkdownCodePreservingLines(rawMarkdown);
	const headings = [];
	const slugCounts = new Map();
	const slugSet = new Set();
	const htmlIds = new Set();
	const headingLevels = { 1: 0, 2: 0, 3: 0, 4: 0, 5: 0, 6: 0 };

	let codeBlocks = 0;
	let untaggedCodeBlocks = 0;
	const codeLanguages = {};
	let inFence = false;
	let fenceChar = "";
	let fenceLen = 0;

	for (let i = 0; i < lines.length; i += 1) {
		const rawLine = lines[i];
		const fenceMatch = rawLine.match(/^\s*(`{3,}|~{3,})(.*)$/);
		if (fenceMatch) {
			const ch = fenceMatch[1][0];
			const len = fenceMatch[1].length;
			if (!inFence) {
				inFence = true;
				fenceChar = ch;
				fenceLen = len;
				codeBlocks += 1;
				const lang = fenceMatch[2].trim().split(/\s+/)[0].toLowerCase();
				if (lang) {
					codeLanguages[lang] = (codeLanguages[lang] || 0) + 1;
				} else {
					untaggedCodeBlocks += 1;
				}
				continue;
			}
			if (ch === fenceChar && len >= fenceLen && /^\s*(`+|~+)\s*$/.test(rawLine)) {
				inFence = false;
				continue;
			}
		}
		if (inFence) {
			continue;
		}
		const headingMatch = rawLine.match(/^\s{0,3}(#{1,6})\s+(.+?)\s*#*\s*$/);
		if (headingMatch) {
			const level = headingMatch[1].length;
			const text = headingMatch[2].trim();
			headingLevels[level] = (headingLevels[level] || 0) + 1;
			let base = slugifyHeading(text);
			if (!base) {
				base = `section-${headings.length + 1}`;
			}
			const count = slugCounts.get(base) || 0;
			slugCounts.set(base, count + 1);
			const finalSlug = count > 0 ? `${base}-${count}` : base;
			headings.push({ level, text, slug: finalSlug, line: i + 1 });
			slugSet.add(finalSlug.toLowerCase());
		}
		const idRx = /\bid=["']([^"']+)["']/gi;
		let idM = null;
		while ((idM = idRx.exec(rawLine)) !== null) {
			htmlIds.add(idM[1].toLowerCase());
		}
	}

	const links = [];
	const mediaRefs = [];

	for (let i = 0; i < cleanLines.length; i += 1) {
		const line = cleanLines[i];
		const lineNo = i + 1;

		const imgRx = /!\[([^\]]*)\]\(([^)\s]+)(?:\s+"[^"]*")?\)/g;
		let m = null;
		while ((m = imgRx.exec(line)) !== null) {
			mediaRefs.push({ line: lineNo, alt: m[1].trim(), rawTarget: m[2].trim(), tag: "markdown-image" });
		}

		const lineWithoutImages = line.replace(/!\[[^\]]*\]\([^)]*\)/g, (s) => " ".repeat(s.length));
		const mdLinkRx = /\[([^\]]+)\]\(([^)\s]+)(?:\s+"[^"]*")?\)/g;
		while ((m = mdLinkRx.exec(lineWithoutImages)) !== null) {
			links.push({ line: lineNo, label: m[1].trim(), rawTarget: m[2].trim() });
		}

		const aHrefRx = /<a\s+[^>]*href=["']([^"']+)["'][^>]*>([\s\S]*?)<\/a>/gi;
		while ((m = aHrefRx.exec(line)) !== null) {
			links.push({ line: lineNo, label: m[2].replace(/<[^>]*>/g, "").trim(), rawTarget: m[1].trim() });
		}

		const htmlMediaRx = /<(?:img|video|source)\s+[^>]*src=["']([^"']+)["'][^>]*>/gi;
		while ((m = htmlMediaRx.exec(line)) !== null) {
			mediaRefs.push({ line: lineNo, alt: "", rawTarget: m[1].trim(), tag: "html-media" });
		}
	}

	const cleanJoined = cleanLines.join("\n");
	const displayMathMatches = cleanJoined.match(/\$\$[\s\S]*?\$\$/g) || [];
	const inlineMathMatches = cleanJoined.replace(/\$\$[\s\S]*?\$\$/g, "").match(/(^|[^\\$])\$([^\n$]+?)\$(?!\d)/g) || [];
	const tableSeparatorMatches = cleanJoined.match(/^\s*\|?(?:\s*:?-{3,}:?\s*\|)+\s*$/gm) || [];

	const words = (String(rawMarkdown || "").match(/\S+/g) || []).length;
	const chars = String(rawMarkdown || "").length;

	return {
		path: docPath,
		lineCount: lines.length,
		wordCount: words,
		charCount: chars,
		readingMinutes: words > 0 ? Math.max(1, Math.ceil(words / 220)) : 0,
		headings,
		headingLevels,
		slugSet,
		htmlIds,
		codeBlocks,
		untaggedCodeBlocks,
		codeLanguages,
		equationCount: displayMathMatches.length + inlineMathMatches.length,
		tableCount: tableSeparatorMatches.length,
		links,
		mediaRefs
	};
}

export class AnalysisController {
	constructor(callbacks = {}) {
		this.rootEl = document.getElementById("view-analysis");
		this.onOpenDoc = callbacks.onOpenDoc || null;
		this.onOpenDepFile = callbacks.onOpenDepFile || null;
		this.activeTab = "overview";
		this.filterQuery = "";
		this.loading = false;
		this.loaded = false;
		this.depsData = null;
		this.docsAudit = null;
		this.codeStats = null;
		this.gitLive = null;
		this.benchmarkResults = [];
		this.existenceCache = new Map();
	}

	async checkPathExists(relPath) {
		const clean = normalizePath(relPath);
		if (!clean) {
			return false;
		}
		if (this.existenceCache.has(clean)) {
			return this.existenceCache.get(clean);
		}
		const checkPromise = (async () => {
			try {
				const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
				const timer = ctrl ? setTimeout(() => ctrl.abort(), 5000) : null;
				let res = await fetch(clean, { method: "HEAD", cache: "no-cache", signal: ctrl ? ctrl.signal : undefined });
				if (res.status === 405 || res.status === 501) {
					res = await fetch(clean, { method: "GET", cache: "no-cache", signal: ctrl ? ctrl.signal : undefined });
				}
				if (timer !== null) {
					clearTimeout(timer);
				}
				return res.ok;
			} catch {
				return false;
			}
		})();
		this.existenceCache.set(clean, checkPromise);
		return checkPromise;
	}

	async load(docsList = [], forceRefresh = false) {
		if (this.loading) {
			return;
		}
		if (this.loaded && !forceRefresh) {
			return;
		}
		this.loading = true;
		if (forceRefresh) {
			this.existenceCache.clear();
		}
		this.renderLoading();

		try {
			let depsData = null;
			try {
				depsData = await fetchJsonFile("docs/dependencies.json");
			} catch {
				depsData = null;
			}
			this.depsData = depsData;
			this.codeStats = depsData ? this.computeCodebaseStats(depsData) : null;
			this.docsAudit = await this.computeDocumentationAudit(docsList, depsData);
			this.benchmarkResults = await this.collectBenchmarkResults(docsList);
			this.loaded = true;
			this.render();
			this.fetchLiveGitHubStatus();
		} finally {
			this.loading = false;
		}
	}

	async fetchLiveGitHubStatus() {
		const gitMeta = this.depsData && this.depsData.metadata ? this.depsData.metadata.git : null;
		const ownerRepo = extractOwnerRepo(gitMeta ? gitMeta.remoteUrl : "");
		const branch = (gitMeta && gitMeta.branch && gitMeta.branch !== "HEAD") ? gitMeta.branch : "main";
		const ctrl = typeof AbortController !== "undefined" ? new AbortController() : null;
		const timer = ctrl ? setTimeout(() => ctrl.abort(), 5000) : null;
		try {
			const [repoRes, commitsRes, runsRes] = await Promise.all([
				fetch(`https://api.github.com/repos/${ownerRepo}`, { signal: ctrl ? ctrl.signal : undefined }),
				fetch(`https://api.github.com/repos/${ownerRepo}/commits?sha=${encodeURIComponent(branch)}&per_page=10`, { signal: ctrl ? ctrl.signal : undefined }),
				fetch(`https://api.github.com/repos/${ownerRepo}/actions/runs?per_page=8`, { signal: ctrl ? ctrl.signal : undefined })
			]);
			const repoJson = repoRes.ok ? await repoRes.json() : null;
			const commitsJson = commitsRes.ok ? await commitsRes.json() : null;
			const runsJson = runsRes.ok ? await runsRes.json() : null;
			this.gitLive = {
				available: Boolean(repoJson || commitsJson || runsJson),
				ownerRepo,
				branch,
				repo: repoJson,
				commits: Array.isArray(commitsJson) ? commitsJson : [],
				workflowRuns: (runsJson && Array.isArray(runsJson.workflow_runs)) ? runsJson.workflow_runs : []
			};
		} catch {
			this.gitLive = { available: false, ownerRepo, branch, repo: null, commits: [], workflowRuns: [] };
		} finally {
			if (timer !== null) {
				clearTimeout(timer);
			}
		}
		if (this.loaded && this.activeTab === "overview") {
			this.render();
		}
	}

	async collectBenchmarkResults(docsList) {
		const entries = (Array.isArray(docsList) ? docsList : []).filter((d) => {
			const p = normalizePath(d.path).toLowerCase();
			return p.startsWith("docs/testing/results/") && p.endsWith(".md") && !p.endsWith("readme.md");
		});
		const results = [];
		await Promise.allSettled(entries.map(async (entry) => {
			try {
				const raw = await fetchTextFile(entry.path, 8000);
				const lines = String(raw || "").split(/\r?\n/);
				const rows = [];
				let headers = [];
				let inTable = false;
				for (const line of lines) {
					const trimmed = line.trim();
					if (!trimmed.startsWith("|")) {
						if (inTable && rows.length > 0) {
							break;
						}
						inTable = false;
						headers = [];
						continue;
					}
					const cells = trimmed.split("|").slice(1, -1).map((c) => c.trim());
					if (cells.length < 2) {
						continue;
					}
					if (cells.every((c) => /^:?-{2,}:?$/.test(c))) {
						inTable = headers.length > 0;
						continue;
					}
					if (!inTable) {
						headers = cells;
					} else {
						const numVal = cells.slice(1).map((c) => Number.parseFloat(c.replace(/[^0-9.\-eE]/g, ""))).find((n) => Number.isFinite(n) && n > 0);
						rows.push({ cells, numericValue: Number.isFinite(numVal) ? numVal : null });
					}
				}
				if (rows.length > 0) {
					const maxNum = rows.reduce((m, r) => (r.numericValue && r.numericValue > m ? r.numericValue : m), 0);
					results.push({
						path: normalizePath(entry.path),
						title: entry.title || entry.path.split("/").pop(),
						headers,
						rows: rows.slice(0, 12),
						maxNumeric: maxNum
					});
				}
			} catch {}
		}));
		results.sort((a, b) => a.path.localeCompare(b.path));
		return results;
	}

	async computeDocumentationAudit(docsList, depsData) {
		const entries = Array.isArray(docsList) ? docsList : [];
		const knownDocSet = new Set(entries.map((d) => normalizePath(d.path)));
		const knownCodeSet = new Set(depsData && depsData.files ? Object.keys(depsData.files).map((p) => normalizePath(p)) : []);

		const docMetaMap = new Map();
		await Promise.allSettled(entries.map(async (entry) => {
			const normPath = normalizePath(entry.path);
			try {
				const raw = await fetchTextFile(normPath, 10000);
				if (normPath.toLowerCase().endsWith(".md")) {
					docMetaMap.set(normPath, extractDocumentAuditData(raw, normPath));
				} else {
					const lines = String(raw || "").split(/\r?\n/);
					const words = (String(raw || "").match(/\S+/g) || []).length;
					docMetaMap.set(normPath, {
						path: normPath,
						lineCount: lines.length,
						wordCount: words,
						charCount: raw.length,
						readingMinutes: words > 0 ? Math.max(1, Math.ceil(words / 220)) : 0,
						headings: [],
						headingLevels: { 1: 0, 2: 0, 3: 0, 4: 0, 5: 0, 6: 0 },
						slugSet: new Set(),
						htmlIds: new Set(),
						codeBlocks: 0,
						untaggedCodeBlocks: 0,
						codeLanguages: {},
						equationCount: 0,
						tableCount: 0,
						links: [],
						mediaRefs: [],
						isPlainText: true
					});
				}
			} catch {}
		}));

		const errors = [];
		const incomingCounts = new Map();
		for (const p of knownDocSet) {
			incomingCounts.set(p, 0);
		}

		let totalInternalLinks = 0;
		let totalExternalLinks = 0;
		let totalMediaRefs = 0;
		const externalDomains = new Map();
		const codeLanguageTotals = new Map();

		for (const [docPath, meta] of docMetaMap.entries()) {
			meta.internalLinkCount = 0;
			meta.externalLinkCount = 0;
			meta.brokenLinkCount = 0;

			for (const [lang, count] of Object.entries(meta.codeLanguages || {})) {
				codeLanguageTotals.set(lang, (codeLanguageTotals.get(lang) || 0) + count);
			}

			for (const link of meta.links) {
				const rawTarget = link.rawTarget;
				if (!rawTarget || /^(?:mailto:|tel:|javascript:)/i.test(rawTarget)) {
					continue;
				}
				if (/^https?:/i.test(rawTarget)) {
					totalExternalLinks += 1;
					meta.externalLinkCount += 1;
					try {
						const host = new URL(rawTarget).hostname;
						externalDomains.set(host, (externalDomains.get(host) || 0) + 1);
					} catch {}
					continue;
				}

				totalInternalLinks += 1;
				meta.internalLinkCount += 1;

				if (rawTarget.startsWith("#")) {
					const sec = decodeURIComponent(rawTarget.slice(1)).toLowerCase();
					if (sec && !meta.slugSet.has(sec) && !meta.htmlIds.has(sec)) {
						meta.brokenLinkCount += 1;
						errors.push({
							sourceDoc: docPath,
							line: link.line,
							type: "BROKEN_ANCHOR",
							target: rawTarget,
							resolved: `${docPath}#${sec}`,
							label: link.label,
							reason: `Anchor "#${sec}" not found in ${docPath}`
						});
					}
					continue;
				}

				const hashIdx = rawTarget.indexOf("#");
				const pathPart = hashIdx >= 0 ? rawTarget.slice(0, hashIdx) : rawTarget;
				const hashPart = hashIdx >= 0 ? decodeURIComponent(rawTarget.slice(hashIdx + 1)) : "";
				const cleanPathPart = pathPart.split("?")[0];
				const resolved = resolveRelativePath(docPath, cleanPathPart);

				if (knownDocSet.has(resolved)) {
					if (resolved !== docPath) {
						incomingCounts.set(resolved, (incomingCounts.get(resolved) || 0) + 1);
					}
					if (hashPart) {
						const targetMeta = docMetaMap.get(resolved);
						const secLower = hashPart.toLowerCase();
						if (targetMeta && !targetMeta.slugSet.has(secLower) && !targetMeta.htmlIds.has(secLower)) {
							meta.brokenLinkCount += 1;
							errors.push({
								sourceDoc: docPath,
								line: link.line,
								type: "BROKEN_ANCHOR",
								target: rawTarget,
								resolved: `${resolved}#${hashPart}`,
								label: link.label,
								reason: `Anchor "#${hashPart}" not found in ${resolved}`
							});
						}
					}
				} else if (knownCodeSet.has(resolved)) {
					continue;
				} else {
					const exists = await this.checkPathExists(resolved);
					if (!exists) {
						meta.brokenLinkCount += 1;
						errors.push({
							sourceDoc: docPath,
							line: link.line,
							type: "BROKEN_FILE_LINK",
							target: rawTarget,
							resolved,
							label: link.label,
							reason: `Target file "${resolved}" does not exist`
						});
					} else if (hashPart && resolved.toLowerCase().endsWith(".md")) {
						try {
							const targetRaw = await fetchTextFile(resolved, 6000);
							const targetMeta = extractDocumentAuditData(targetRaw, resolved);
							const secLower = hashPart.toLowerCase();
							if (!targetMeta.slugSet.has(secLower) && !targetMeta.htmlIds.has(secLower)) {
								meta.brokenLinkCount += 1;
								errors.push({
									sourceDoc: docPath,
									line: link.line,
									type: "BROKEN_ANCHOR",
									target: rawTarget,
									resolved: `${resolved}#${hashPart}`,
									label: link.label,
									reason: `Anchor "#${hashPart}" not found in ${resolved}`
								});
							}
						} catch {}
					}
				}
			}

			for (const media of meta.mediaRefs) {
				const rawTarget = media.rawTarget;
				if (!rawTarget || /^(?:https?:|data:)/i.test(rawTarget)) {
					continue;
				}
				totalMediaRefs += 1;
				const cleanTarget = rawTarget.split("?")[0].split("#")[0];
				const resolved = resolveRelativePath(docPath, cleanTarget);
				const exists = await this.checkPathExists(resolved);
				if (!exists) {
					meta.brokenLinkCount += 1;
					errors.push({
						sourceDoc: docPath,
						line: media.line,
						type: "BROKEN_MEDIA_LINK",
						target: rawTarget,
						resolved,
						label: media.alt || media.tag,
						reason: `Media file "${resolved}" not found`
					});
				}
			}
		}

		const docList = Array.from(docMetaMap.values()).sort((a, b) => a.path.localeCompare(b.path));
		for (const d of docList) {
			d.incomingLinkCount = incomingCounts.get(d.path) || 0;
		}

		const orphanDocs = docList.filter((d) => {
			const lower = d.path.toLowerCase();
			if (lower === "readme.md" || lower === "license" || lower === "licence" || lower === "contributing.md" || lower === "code_of_conduct.md") {
				return false;
			}
			return d.incomingLinkCount === 0;
		});

		const docsMissingH1 = docList.filter((d) => !d.isPlainText && (d.headingLevels[1] || 0) === 0);
		const totalWords = docList.reduce((acc, d) => acc + d.wordCount, 0);
		const totalLines = docList.reduce((acc, d) => acc + d.lineCount, 0);
		const totalEquations = docList.reduce((acc, d) => acc + d.equationCount, 0);
		const totalCodeBlocks = docList.reduce((acc, d) => acc + d.codeBlocks, 0);
		const totalUntaggedCodeBlocks = docList.reduce((acc, d) => acc + d.untaggedCodeBlocks, 0);
		const totalTables = docList.reduce((acc, d) => acc + d.tableCount, 0);

		errors.sort((a, b) => a.sourceDoc.localeCompare(b.sourceDoc) || a.line - b.line);

		const reportText = this.buildTextErrorReport({
			docsScanned: docList.length,
			totalInternalLinks,
			totalMediaRefs,
			errors,
			orphanDocs,
			docsMissingH1
		});

		return {
			docs: docList,
			errors,
			orphanDocs,
			docsMissingH1,
			totalInternalLinks,
			totalExternalLinks,
			totalMediaRefs,
			totalWords,
			totalLines,
			totalEquations,
			totalCodeBlocks,
			totalUntaggedCodeBlocks,
			totalTables,
			externalDomains: Array.from(externalDomains.entries()).sort((a, b) => b[1] - a[1]),
			codeLanguageTotals: Array.from(codeLanguageTotals.entries()).sort((a, b) => b[1] - a[1]),
			reportText
		};
	}

	buildTextErrorReport({ docsScanned, totalInternalLinks, totalMediaRefs, errors, orphanDocs, docsMissingH1 }) {
		const timestamp = new Date().toISOString().replace("T", " ").slice(0, 19) + " UTC";
		const brokenFiles = errors.filter((e) => e.type === "BROKEN_FILE_LINK").length;
		const brokenAnchors = errors.filter((e) => e.type === "BROKEN_ANCHOR").length;
		const brokenMedia = errors.filter((e) => e.type === "BROKEN_MEDIA_LINK").length;

		const out = [];
		out.push("DOCUMENTATION LINK & STRUCTURE AUDIT REPORT");
		out.push(`Generated: ${timestamp}`);
		out.push(`Documents scanned: ${docsScanned} | Internal links checked: ${totalInternalLinks} | Media refs checked: ${totalMediaRefs}`);
		out.push(`Errors found: ${errors.length} (Broken file links: ${brokenFiles}, Broken anchors: ${brokenAnchors}, Broken media: ${brokenMedia})`);
		out.push(`Orphan documents: ${orphanDocs.length} | Markdown files missing H1: ${docsMissingH1.length}`);
		out.push("");

		if (errors.length === 0) {
			out.push("No broken inter-document links, anchors, or media references detected.");
		} else {
			out.push("BROKEN LINKS & ANCHORS");
			out.push("----------------------");
			let currentDoc = null;
			for (const err of errors) {
				if (err.sourceDoc !== currentDoc) {
					if (currentDoc !== null) {
						out.push("");
					}
					currentDoc = err.sourceDoc;
					out.push(`[${currentDoc}]`);
				}
				const labelPart = err.label ? ` | text: "${err.label}"` : "";
				out.push(`  Line ${err.line}: [${err.type}] ${err.target} -> ${err.reason}${labelPart}`);
			}
		}

		if (orphanDocs.length > 0) {
			out.push("");
			out.push("ORPHAN DOCUMENTS (0 INCOMING LINKS)");
			out.push("-----------------------------------");
			for (const d of orphanDocs) {
				out.push(`  - ${d.path} (${d.lineCount} lines, ${d.wordCount} words)`);
			}
		}

		if (docsMissingH1.length > 0) {
			out.push("");
			out.push("MARKDOWN DOCUMENTS MISSING H1 HEADING");
			out.push("-------------------------------------");
			for (const d of docsMissingH1) {
				out.push(`  - ${d.path}`);
			}
		}

		return out.join("\n");
	}

	computeCodebaseStats(depsData) {
		const filesMap = depsData.files || {};
		const allFiles = Object.values(filesMap);
		const meta = depsData.metadata || {};
		const scan = meta.scanStats || {};
		const summary = depsData.summary || {};

		const totalFiles = allFiles.length;
		const totalLines = scan.totalLines || allFiles.reduce((s, f) => s + (f.lines || 0), 0);
		const totalCodeLines = scan.totalCodeLines || allFiles.reduce((s, f) => s + (f.codeLines || 0), 0);
		const totalCommentLines = scan.totalCommentLines || allFiles.reduce((s, f) => s + (f.commentLines || 0), 0);
		const totalBlankLines = scan.totalBlankLines || allFiles.reduce((s, f) => s + (f.blankLines || 0), 0);
		const totalEdges = scan.totalInternalEdges || allFiles.reduce((s, f) => s + (f.dependencyCount || 0), 0);

		const commentDensity = totalCodeLines > 0 ? ((totalCommentLines / totalCodeLines) * 100) : 0;
		const graphDensity = totalFiles > 1 ? (totalEdges / (totalFiles * (totalFiles - 1))) : 0;
		const avgDegree = totalFiles > 0 ? (totalEdges / totalFiles) : 0;
		const avgLinesPerFile = totalFiles > 0 ? (totalLines / totalFiles) : 0;

		const eolDist = {};
		const nameToPaths = new Map();
		const dirStats = new Map();
		const missingPragmaOnce = [];
		const mixedOrCrlfFiles = [];
		const isolatedFiles = [];
		const unresolvedMap = new Map();
		const dirtyFiles = [];

		for (const f of allFiles) {
			const eol = f.eol || "NONE";
			eolDist[eol] = (eolDist[eol] || 0) + 1;

			if (!nameToPaths.has(f.name)) {
				nameToPaths.set(f.name, []);
			}
			nameToPaths.get(f.name).push(f.relativePath);

			const dir = f.directory || ".";
			if (!dirStats.has(dir)) {
				dirStats.set(dir, { dir, files: 0, lines: 0, codeLines: 0, commentLines: 0, blankLines: 0, sizeBytes: 0, languages: new Set() });
			}
			const ds = dirStats.get(dir);
			ds.files += 1;
			ds.lines += f.lines || 0;
			ds.codeLines += f.codeLines || 0;
			ds.commentLines += f.commentLines || 0;
			ds.blankLines += f.blankLines || 0;
			ds.sizeBytes += f.sizeBytes || 0;
			if (f.language) {
				ds.languages.add(f.language);
			}

			if (f.category === "header" && !f.hasPragmaOnce) {
				missingPragmaOnce.push(f.relativePath);
			}
			if (f.eol === "MIXED") {
				mixedOrCrlfFiles.push({ path: f.relativePath, eol: f.eol });
			}
			if ((f.dependencyCount || 0) === 0 && (f.dependentCount || 0) === 0) {
				isolatedFiles.push(f.relativePath);
			}
			if (f.gitStatus && f.gitStatus !== "clean") {
				dirtyFiles.push({ path: f.relativePath, status: f.gitStatus });
			}

			const unresolved = (f.includes && f.includes.unresolved) || [];
			for (const inc of unresolved) {
				if (!unresolvedMap.has(inc)) {
					unresolvedMap.set(inc, []);
				}
				unresolvedMap.get(inc).push(f.relativePath);
			}
		}

		const duplicateNames = [];
		for (const [name, paths] of nameToPaths.entries()) {
			if (paths.length > 1) {
				duplicateNames.push({ name, paths });
			}
		}
		duplicateNames.sort((a, b) => b.paths.length - a.paths.length || a.name.localeCompare(b.name));

		const couplingHotspots = allFiles
			.map((f) => ({
				path: f.relativePath,
				inDeg: f.dependentCount || 0,
				outDeg: f.dependencyCount || 0,
				score: (f.dependentCount || 0) * (f.dependencyCount || 0),
				depth: f.dependencyDepth || 0,
				lines: f.lines || 0
			}))
			.filter((x) => x.inDeg + x.outDeg > 0)
			.sort((a, b) => b.score - a.score || (b.inDeg + b.outDeg) - (a.inDeg + a.outDeg))
			.slice(0, 15);

		const deepestFiles = allFiles
			.slice()
			.sort((a, b) => (b.dependencyDepth || 0) - (a.dependencyDepth || 0) || (b.dependencyCount || 0) - (a.dependencyCount || 0))
			.slice(0, 15);

		const dirList = Array.from(dirStats.values()).sort((a, b) => b.codeLines - a.codeLines);
		const unresolvedList = Array.from(unresolvedMap.entries())
			.map(([include, usedBy]) => ({ include, usedBy }))
			.sort((a, b) => b.usedBy.length - a.usedBy.length || a.include.localeCompare(b.include));

		return {
			meta,
			scan,
			summary,
			totalFiles,
			totalLines,
			totalCodeLines,
			totalCommentLines,
			totalBlankLines,
			totalEdges,
			commentDensity,
			graphDensity,
			avgDegree,
			avgLinesPerFile,
			eolDist,
			missingPragmaOnce,
			mixedOrCrlfFiles,
			isolatedFiles,
			duplicateNames,
			couplingHotspots,
			deepestFiles,
			dirList,
			unresolvedList,
			dirtyFiles
		};
	}

	renderLoading() {
		if (!this.rootEl) {
			return;
		}
		this.rootEl.innerHTML = `<div class="analysis-toolbar"><div class="toolbar-stats">Developer Analysis</div></div><div class="analysis-scroll-area"><div class="loading-indicator"><span class="loading-spinner" aria-hidden="true"></span><span>Running deep codebase & documentation audit...</span></div></div>`;
	}

	render() {
		if (!this.rootEl) {
			return;
		}
		const tabs = [
			["overview", "Overview & Git"],
			["docs", `Docs Audit (${this.docsAudit ? this.docsAudit.errors.length : 0})`],
			["codebase", "Codebase & Hotspots"],
			["health", "Code Health & Anomalies"],
			["breakdown", "Directories & Languages"]
		];

		let html = `<div class="analysis-toolbar">`;
		html += `<div class="analysis-tabs" role="tablist">`;
		for (const [id, label] of tabs) {
			html += `<button type="button" class="analysis-tab${this.activeTab === id ? " is-active" : ""}" data-analysis-tab="${id}">${escapeHtml(label)}</button>`;
		}
		html += `</div>`;
		html += `<div class="toolbar-group">`;
		html += `<input type="search" id="analysis-filter-input" class="search-input" style="width:210px" placeholder="Filter rows..." value="${escapeHtml(this.filterQuery)}">`;
		html += `<button type="button" id="analysis-refresh-btn" class="btn-secondary btn-sm">Re-run Audit</button>`;
		html += `</div></div>`;

		html += `<div class="analysis-scroll-area"><div class="analysis-container">`;
		if (this.activeTab === "overview") {
			html += this.renderOverviewTab();
		} else if (this.activeTab === "docs") {
			html += this.renderDocsAuditTab();
		} else if (this.activeTab === "codebase") {
			html += this.renderCodebaseTab();
		} else if (this.activeTab === "health") {
			html += this.renderHealthTab();
		} else if (this.activeTab === "breakdown") {
			html += this.renderBreakdownTab();
		}
		html += `</div></div>`;

		this.rootEl.innerHTML = html;
		this.bindRenderedEvents();
	}

	matchesFilter(text) {
		if (!this.filterQuery) {
			return true;
		}
		return String(text || "").toLowerCase().includes(this.filterQuery);
	}

	renderOverviewTab() {
		const cs = this.codeStats;
		const da = this.docsAudit;
		const git = (cs && cs.meta && cs.meta.git) || {};
		const cmake = (cs && cs.meta && cs.meta.cmakeProject) || {};

		let html = `<div class="analysis-kpi-grid">`;
		html += this.kpiCard("Source Files", cs ? formatNumber(cs.totalFiles) : "-", cs ? `${formatNumber(cs.totalEdges)} internal edges` : "No JSON");
		html += this.kpiCard("Code Lines", cs ? formatNumber(cs.totalCodeLines) : "-", cs ? `${cs.commentDensity.toFixed(1)}% comment/code` : "-");
		html += this.kpiCard("Documentation", da ? `${da.docs.length} files` : "-", da ? `${formatNumber(da.totalWords)} words | ${da.totalEquations} eq` : "-");
		html += this.kpiCard("Doc Link Errors", da ? String(da.errors.length) : "-", da ? `${da.orphanDocs.length} orphans | ${da.docsMissingH1.length} no-H1` : "-", da && da.errors.length > 0 ? "error" : "ok");
		html += this.kpiCard("Dependency Cycles", cs ? String((cs.summary.circularDependencies || []).length) : "-", cs ? `Max depth ${cs.scan.maxDependencyDepth || 0}` : "-");
		html += this.kpiCard("Graph Density", cs ? cs.graphDensity.toFixed(4) : "-", cs ? `Avg ${cs.avgDegree.toFixed(2)} edges/file` : "-");
		html += this.kpiCard("Codebase Size", cs ? formatBytes(cs.scan.totalSizeBytes) : "-", cs ? `Avg ${cs.avgLinesPerFile.toFixed(0)} lines/file` : "-");
		html += this.kpiCard("Git State", git.shortCommit || "-", git.isDirty ? `Dirty (${git.modifiedCount} modified)` : "Clean working tree", git.isDirty ? "warn" : "ok");
		html += `</div>`;

		html += `<div class="analysis-grid-2">`;
		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Local Git & Build Metadata</span></div><div class="analysis-panel-body"><table class="kv-table">`;
		html += `<tr><th>Project</th><td>${escapeHtml((cs && cs.meta.projectName) || "-")} v${escapeHtml((cs && cs.meta.projectVersion) || "-")}</td></tr>`;
		html += `<tr><th>CMake / C++</th><td>${escapeHtml(cmake.cmakeMinimumVersion || "-")} / C++${escapeHtml(cmake.cxxStandard || "-")}</td></tr>`;
		html += `<tr><th>Branch</th><td>${escapeHtml(git.branch || "-")}</td></tr>`;
		html += `<tr><th>Commit SHA</th><td>${escapeHtml(git.commit || "-")}</td></tr>`;
		html += `<tr><th>Tag</th><td>${escapeHtml(git.tag || "-")}</td></tr>`;
		html += `<tr><th>Remote URL</th><td>${escapeHtml(git.remoteUrl || "-")}</td></tr>`;
		html += `<tr><th>Dirty Files</th><td>${git.isDirty ? `${git.modifiedCount} modified` : "0 (clean)"}</td></tr>`;
		html += `<tr><th>JSON Scan</th><td>v${escapeHtml(String((cs && cs.meta.version) || "-"))} | ${escapeHtml((cs && cs.meta.generatedAtUtc || "-").slice(0, 19).replace("T", " "))} UTC</td></tr>`;
		html += `<tr><th>Scan Perf</th><td>${cs ? `${cs.scan.durationMs || 0} ms (cached ${cs.scan.cachedFiles || 0}, analyzed ${cs.scan.analyzedFiles || 0})` : "-"}</td></tr>`;
		html += `</table></div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Remote GitHub Repository</span></div><div class="analysis-panel-body">`;
		if (!this.gitLive) {
			html += `<div class="analysis-empty">Querying GitHub API...</div>`;
		} else if (!this.gitLive.available) {
			html += `<div class="analysis-empty">GitHub API unavailable or rate-limited for ${escapeHtml(this.gitLive.ownerRepo)}.</div>`;
		} else {
			const r = this.gitLive.repo || {};
			const commits = this.gitLive.commits || [];
			const latestSha = commits.length > 0 ? commits[0].sha : "";
			const isStale = Boolean(latestSha && git.commit && latestSha !== git.commit);
			html += `<table class="kv-table">`;
			html += `<tr><th>Repository</th><td>${escapeHtml(this.gitLive.ownerRepo)}</td></tr>`;
			html += `<tr><th>Sync vs JSON</th><td>${isStale ? `<span class="analysis-badge analysis-badge-warn">Behind HEAD (${latestSha.slice(0, 7)})</span>` : `<span class="analysis-badge analysis-badge-ok">Up to date</span>`}</td></tr>`;
			html += `<tr><th>Default Branch</th><td>${escapeHtml(r.default_branch || "-")}</td></tr>`;
			html += `<tr><th>Stars / Forks / Issues</th><td>${r.stargazers_count ?? "-"} / ${r.forks_count ?? "-"} / ${r.open_issues_count ?? "-"}</td></tr>`;
			html += `<tr><th>Repo Size</th><td>${r.size ? `${formatNumber(r.size)} KB` : "-"}</td></tr>`;
			html += `<tr><th>Last Push</th><td>${escapeHtml((r.pushed_at || "-").slice(0, 19).replace("T", " "))} UTC</td></tr>`;
			html += `</table>`;
			if (commits.length > 0) {
				html += `<table class="analysis-table"><thead><tr><th>SHA</th><th>Message</th><th>Author</th><th>Date</th></tr></thead><tbody>`;
				for (const c of commits.slice(0, 8)) {
					const msg = ((c.commit && c.commit.message) || "").split("\n")[0];
					const author = (c.commit && c.commit.author && c.commit.author.name) || "-";
					const date = ((c.commit && c.commit.author && c.commit.author.date) || "").slice(0, 10);
					html += `<tr><td class="mono">${escapeHtml(c.sha.slice(0, 7))}</td><td>${escapeHtml(msg)}</td><td>${escapeHtml(author)}</td><td class="mono">${escapeHtml(date)}</td></tr>`;
				}
				html += `</tbody></table>`;
			}
		}
		html += `</div></div></div>`;

		if (this.gitLive && Array.isArray(this.gitLive.workflowRuns) && this.gitLive.workflowRuns.length > 0) {
			html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>CI/CD Workflow Runs (${this.gitLive.workflowRuns.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Workflow</th><th>Branch</th><th>Event</th><th>Status</th><th>Commit</th><th>Updated</th></tr></thead><tbody>`;
			for (const run of this.gitLive.workflowRuns) {
				if (!this.matchesFilter(`${run.name} ${run.head_branch} ${run.conclusion || run.status}`)) {
					continue;
				}
				const outcome = run.conclusion || run.status || "unknown";
				const badgeTone = outcome === "success" ? "ok" : (outcome === "failure" || outcome === "timed_out" ? "error" : "warn");
				const sha = (run.head_sha || "").slice(0, 7);
				const updated = (run.updated_at || "").slice(0, 16).replace("T", " ");
				html += `<tr><td><a class="dl-ext-link" href="${escapeHtml(run.html_url)}" target="_blank" rel="noopener noreferrer">${escapeHtml(run.name || "-")}</a></td><td class="mono">${escapeHtml(run.head_branch || "-")}</td><td class="mono">${escapeHtml(run.event || "-")}</td><td><span class="analysis-badge analysis-badge-${badgeTone}">${escapeHtml(outcome)}</span></td><td class="mono">${escapeHtml(sha || "-")}</td><td class="mono">${escapeHtml(updated)} UTC</td></tr>`;
			}
			html += `</tbody></table></div></div>`;
		}

		if (this.benchmarkResults && this.benchmarkResults.length > 0) {
			html += `<div class="analysis-grid-2">`;
			for (const bench of this.benchmarkResults) {
				if (!this.matchesFilter(`${bench.title} ${bench.path}`)) {
					continue;
				}
				html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>${escapeHtml(bench.title)}</span><button type="button" class="node-jump-btn" data-open-doc="${escapeHtml(bench.path)}">Open</button></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr>`;
				for (const h of bench.headers) {
					html += `<th>${escapeHtml(h)}</th>`;
				}
				if (bench.maxNumeric > 0) {
					html += `<th>Scale</th>`;
				}
				html += `</tr></thead><tbody>`;
				for (const r of bench.rows) {
					html += `<tr>`;
					for (let ci = 0; ci < r.cells.length; ci += 1) {
						html += `<td${ci > 0 ? ' class="mono"' : ""}>${escapeHtml(r.cells[ci])}</td>`;
					}
					if (bench.maxNumeric > 0) {
						const pct = r.numericValue ? Math.min(100, Math.max(2, (r.numericValue / bench.maxNumeric) * 100)) : 0;
						html += `<td><div class="analysis-bar-wrap"><div class="analysis-bar-track"><div class="analysis-bar-fill" style="width:${pct.toFixed(1)}%"></div></div></div></td>`;
					}
					html += `</tr>`;
				}
				html += `</tbody></table></div></div>`;
			}
			html += `</div>`;
		}

		if (cs && cs.dirtyFiles.length > 0) {
			html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Working Tree Modified Files (${cs.dirtyFiles.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Status</th><th>Path</th></tr></thead><tbody>`;
			for (const df of cs.dirtyFiles) {
				if (!this.matchesFilter(df.path)) {
					continue;
				}
				html += `<tr><td><span class="analysis-badge analysis-badge-warn">${escapeHtml(df.status)}</span></td><td class="mono"><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(df.path)}">${escapeHtml(df.path)}</button></td></tr>`;
			}
			html += `</tbody></table></div></div>`;
		}

		return html;
	}

	renderDocsAuditTab() {
		const da = this.docsAudit;
		if (!da) {
			return `<div class="analysis-empty">Documentation audit unavailable.</div>`;
		}

		let html = `<div class="analysis-kpi-grid">`;
		html += this.kpiCard("Broken File Links", String(da.errors.filter((e) => e.type === "BROKEN_FILE_LINK").length), "Missing target files", da.errors.some((e) => e.type === "BROKEN_FILE_LINK") ? "error" : "ok");
		html += this.kpiCard("Broken Anchors", String(da.errors.filter((e) => e.type === "BROKEN_ANCHOR").length), "Missing section IDs", da.errors.some((e) => e.type === "BROKEN_ANCHOR") ? "error" : "ok");
		html += this.kpiCard("Broken Media Links", String(da.errors.filter((e) => e.type === "BROKEN_MEDIA_LINK").length), "Missing images/videos", da.errors.some((e) => e.type === "BROKEN_MEDIA_LINK") ? "error" : "ok");
		html += this.kpiCard("Orphan Docs", String(da.orphanDocs.length), "0 incoming links", da.orphanDocs.length > 0 ? "warn" : "ok");
		html += this.kpiCard("Internal Links", formatNumber(da.totalInternalLinks), `${formatNumber(da.totalExternalLinks)} external links`);
		html += this.kpiCard("Code Blocks", formatNumber(da.totalCodeBlocks), `${da.totalUntaggedCodeBlocks} untagged blocks`);
		html += `</div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Text Error Report</span><div class="toolbar-group"><button type="button" id="analysis-copy-report" class="btn-secondary btn-sm">Copy Report</button><button type="button" id="analysis-download-report" class="btn-secondary btn-sm">Download .txt</button></div></div><div class="analysis-panel-body"><pre class="analysis-report-box">${escapeHtml(da.reportText)}</pre></div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Broken Inter-Doc & Media Links (${da.errors.length})</span></div><div class="analysis-panel-body">`;
		if (da.errors.length === 0) {
			html += `<div class="analysis-empty">All checked inter-document links, section anchors, and media references are valid.</div>`;
		} else {
			html += `<table class="analysis-table"><thead><tr><th>Source Document</th><th class="num">Line</th><th>Type</th><th>Target</th><th>Link Text</th><th>Reason</th></tr></thead><tbody>`;
			for (const err of da.errors) {
				if (!this.matchesFilter(`${err.sourceDoc} ${err.target} ${err.reason} ${err.type}`)) {
					continue;
				}
				html += `<tr><td class="mono"><button type="button" class="node-jump-btn" data-open-doc="${escapeHtml(err.sourceDoc)}">${escapeHtml(err.sourceDoc)}</button></td><td class="num">${err.line}</td><td><span class="analysis-badge analysis-badge-error">${escapeHtml(err.type)}</span></td><td class="mono">${escapeHtml(err.target)}</td><td>${escapeHtml(err.label || "-")}</td><td>${escapeHtml(err.reason)}</td></tr>`;
			}
			html += `</tbody></table>`;
		}
		html += `</div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Per-Document Metrics (${da.docs.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Document</th><th class="num">Lines</th><th class="num">Words</th><th class="num">Headings</th><th class="num">Code</th><th class="num">Math</th><th class="num">Tables</th><th class="num">In</th><th class="num">Out</th><th class="num">Ext</th><th class="num">Errors</th></tr></thead><tbody>`;
		for (const d of da.docs) {
			if (!this.matchesFilter(d.path)) {
				continue;
			}
			const errBadge = d.brokenLinkCount > 0 ? `<span class="analysis-badge analysis-badge-error">${d.brokenLinkCount}</span>` : "0";
			html += `<tr><td class="mono"><button type="button" class="node-jump-btn" data-open-doc="${escapeHtml(d.path)}">${escapeHtml(d.path)}</button></td><td class="num">${d.lineCount}</td><td class="num">${formatNumber(d.wordCount)}</td><td class="num">${d.headings.length}</td><td class="num">${d.codeBlocks}</td><td class="num">${d.equationCount}</td><td class="num">${d.tableCount}</td><td class="num">${d.incomingLinkCount}</td><td class="num">${d.internalLinkCount}</td><td class="num">${d.externalLinkCount}</td><td class="num">${errBadge}</td></tr>`;
		}
		html += `</tbody></table></div></div>`;

		if (da.externalDomains.length > 0 || da.codeLanguageTotals.length > 0) {
			html += `<div class="analysis-grid-2">`;
			html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>External Link Domains (${da.externalDomains.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Domain</th><th class="num">Links</th></tr></thead><tbody>`;
			for (const [host, count] of da.externalDomains) {
				if (!this.matchesFilter(host)) {
					continue;
				}
				html += `<tr><td class="mono">${escapeHtml(host)}</td><td class="num">${count}</td></tr>`;
			}
			html += `</tbody></table></div></div>`;
			html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Code Block Languages</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Language</th><th class="num">Blocks</th></tr></thead><tbody>`;
			for (const [lang, count] of da.codeLanguageTotals) {
				html += `<tr><td class="mono">${escapeHtml(lang)}</td><td class="num">${count}</td></tr>`;
			}
			if (da.totalUntaggedCodeBlocks > 0) {
				html += `<tr><td class="mono">(untagged)</td><td class="num">${da.totalUntaggedCodeBlocks}</td></tr>`;
			}
			html += `</tbody></table></div></div></div>`;
		}

		return html;
	}

	renderCodebaseTab() {
		const cs = this.codeStats;
		if (!cs) {
			return `<div class="analysis-empty">docs/dependencies.json is unavailable.</div>`;
		}

		let html = `<div class="analysis-grid-2">`;
		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Coupling Hotspots (Fan-In x Fan-Out)</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>File</th><th class="num">In</th><th class="num">Out</th><th class="num">Score</th><th class="num">Depth</th></tr></thead><tbody>`;
		for (const item of cs.couplingHotspots) {
			if (!this.matchesFilter(item.path)) {
				continue;
			}
			html += `<tr><td class="mono"><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(item.path)}">${escapeHtml(item.path)}</button></td><td class="num">${item.inDeg}</td><td class="num">${item.outDeg}</td><td class="num">${item.score}</td><td class="num">${item.depth}</td></tr>`;
		}
		html += `</tbody></table></div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Deepest Dependency Chains</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>File</th><th class="num">Depth</th><th class="num">Out</th><th class="num">Lines</th></tr></thead><tbody>`;
		for (const f of cs.deepestFiles) {
			if (!this.matchesFilter(f.relativePath)) {
				continue;
			}
			html += `<tr><td class="mono"><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(f.relativePath)}">${escapeHtml(f.relativePath)}</button></td><td class="num">${f.dependencyDepth}</td><td class="num">${f.dependencyCount}</td><td class="num">${f.lines}</td></tr>`;
		}
		html += `</tbody></table></div></div></div>`;

		const extEntries = Object.entries(cs.summary.externalLibraries || {});
		html += `<div class="analysis-grid-2">`;
		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Largest Files</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>File</th><th class="num">Lines</th><th class="num">Size</th></tr></thead><tbody>`;
		for (const item of (cs.summary.topLargestFiles || [])) {
			if (!this.matchesFilter(item.path)) {
				continue;
			}
			html += `<tr><td class="mono"><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(item.path)}">${escapeHtml(item.path)}</button></td><td class="num">${formatNumber(item.lines)}</td><td class="num">${formatBytes(item.sizeBytes)}</td></tr>`;
		}
		html += `</tbody></table></div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>External Libraries (${extEntries.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Library</th><th class="num">Files</th><th>Sample User</th></tr></thead><tbody>`;
		for (const [lib, info] of extEntries) {
			if (!this.matchesFilter(lib)) {
				continue;
			}
			const sample = info.usedBy && info.usedBy.length > 0 ? info.usedBy[0] : "";
			html += `<tr><td class="mono">${escapeHtml(lib)}</td><td class="num">${info.usageCount}</td><td class="mono">${sample ? `<button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(sample)}">${escapeHtml(sample)}</button>` : "-"}</td></tr>`;
		}
		html += `</tbody></table></div></div></div>`;

		return html;
	}

	renderHealthTab() {
		const cs = this.codeStats;
		if (!cs) {
			return `<div class="analysis-empty">docs/dependencies.json is unavailable.</div>`;
		}

		const cycles = cs.summary.circularDependencies || [];
		let html = `<div class="analysis-kpi-grid">`;
		html += this.kpiCard("Circular Cycles", String(cycles.length), "Dependency loops", cycles.length > 0 ? "error" : "ok");
		html += this.kpiCard("Unresolved Includes", String(cs.unresolvedList.length), "Distinct missing paths", cs.unresolvedList.length > 0 ? "warn" : "ok");
		html += this.kpiCard("Missing #pragma once", String(cs.missingPragmaOnce.length), "Header files", cs.missingPragmaOnce.length > 0 ? "warn" : "ok");
		html += this.kpiCard("Mixed EOL Files", String(cs.mixedOrCrlfFiles.length), Object.entries(cs.eolDist).map(([k, v]) => `${k}:${v}`).join(" "));
		html += this.kpiCard("Duplicate Filenames", String(cs.duplicateNames.length), "Same name across dirs");
		html += this.kpiCard("Isolated Files", String(cs.isolatedFiles.length), "0 in & 0 out edges");
		html += `</div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Unresolved Includes (${cs.unresolvedList.length})</span></div><div class="analysis-panel-body">`;
		if (cs.unresolvedList.length === 0) {
			html += `<div class="analysis-empty">No unresolved local includes detected.</div>`;
		} else {
			html += `<table class="analysis-table"><thead><tr><th>Include Target</th><th class="num">Count</th><th>Referenced By</th></tr></thead><tbody>`;
			for (const item of cs.unresolvedList) {
				if (!this.matchesFilter(`${item.include} ${item.usedBy.join(" ")}`)) {
					continue;
				}
				const links = item.usedBy.slice(0, 4).map((p) => `<button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(p)}">${escapeHtml(p)}</button>`).join(", ");
				const extra = item.usedBy.length > 4 ? ` (+${item.usedBy.length - 4})` : "";
				html += `<tr><td class="mono">${escapeHtml(item.include)}</td><td class="num">${item.usedBy.length}</td><td class="mono">${links}${extra}</td></tr>`;
			}
			html += `</tbody></table>`;
		}
		html += `</div></div>`;

		html += `<div class="analysis-grid-2">`;
		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Circular Dependencies (${cycles.length})</span></div><div class="analysis-panel-body">`;
		if (cycles.length === 0) {
			html += `<div class="analysis-empty">No circular dependencies detected.</div>`;
		} else {
			html += `<ul class="link-list">`;
			for (const c of cycles) {
				html += `<li><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(c[0])}">${escapeHtml(c.join(" -> "))}</button></li>`;
			}
			html += `</ul>`;
		}
		html += `</div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Headers Missing #pragma once (${cs.missingPragmaOnce.length})</span></div><div class="analysis-panel-body">`;
		if (cs.missingPragmaOnce.length === 0) {
			html += `<div class="analysis-empty">All headers use #pragma once.</div>`;
		} else {
			html += `<ul class="link-list">`;
			for (const p of cs.missingPragmaOnce) {
				if (!this.matchesFilter(p)) {
					continue;
				}
				html += `<li><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(p)}">${escapeHtml(p)}</button></li>`;
			}
			html += `</ul>`;
		}
		html += `</div></div></div>`;

		if (cs.duplicateNames.length > 0 || cs.isolatedFiles.length > 0) {
			html += `<div class="analysis-grid-2">`;
			html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Duplicate Filenames (${cs.duplicateNames.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Name</th><th>Paths</th></tr></thead><tbody>`;
			for (const d of cs.duplicateNames) {
				if (!this.matchesFilter(`${d.name} ${d.paths.join(" ")}`)) {
					continue;
				}
				html += `<tr><td class="mono">${escapeHtml(d.name)}</td><td class="mono">${d.paths.map((p) => `<button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(p)}">${escapeHtml(p)}</button>`).join("<br>")}</td></tr>`;
			}
			html += `</tbody></table></div></div>`;

			html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>Isolated Files (${cs.isolatedFiles.length})</span></div><div class="analysis-panel-body"><ul class="link-list">`;
			for (const p of cs.isolatedFiles) {
				if (!this.matchesFilter(p)) {
					continue;
				}
				html += `<li><button type="button" class="node-jump-btn" data-dep-file="${escapeHtml(p)}">${escapeHtml(p)}</button></li>`;
			}
			html += `</ul></div></div></div>`;
		}

		return html;
	}

	renderBreakdownTab() {
		const cs = this.codeStats;
		if (!cs) {
			return `<div class="analysis-empty">docs/dependencies.json is unavailable.</div>`;
		}

		let html = `<div class="analysis-panel"><div class="analysis-panel-header"><span>By Language</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Language</th><th class="num">Files</th><th class="num">% Files</th><th class="num">Lines</th><th class="num">Code</th><th class="num">Avg Lines</th><th class="num">Size</th></tr></thead><tbody>`;
		for (const [lang, info] of Object.entries(cs.summary.byLanguage || {})) {
			if (!this.matchesFilter(lang)) {
				continue;
			}
			const pct = cs.totalFiles > 0 ? ((info.files / cs.totalFiles) * 100).toFixed(1) : "0.0";
			const avg = info.files > 0 ? (info.lines / info.files).toFixed(0) : "0";
			html += `<tr><td>${escapeHtml(lang)}</td><td class="num">${info.files}</td><td class="num">${pct}%</td><td class="num">${formatNumber(info.lines)}</td><td class="num">${formatNumber(info.codeLines)}</td><td class="num">${avg}</td><td class="num">${formatBytes(info.sizeBytes)}</td></tr>`;
		}
		html += `</tbody></table></div></div>`;

		html += `<div class="analysis-panel"><div class="analysis-panel-header"><span>By Directory (${cs.dirList.length})</span></div><div class="analysis-panel-body"><table class="analysis-table"><thead><tr><th>Directory</th><th class="num">Files</th><th class="num">Lines</th><th class="num">Code</th><th class="num">Comments</th><th class="num">Comment %</th><th class="num">Size</th><th>Languages</th></tr></thead><tbody>`;
		for (const d of cs.dirList) {
			if (!this.matchesFilter(d.dir)) {
				continue;
			}
			const cPct = d.codeLines > 0 ? ((d.commentLines / d.codeLines) * 100).toFixed(1) : "0.0";
			html += `<tr><td class="mono">${escapeHtml(d.dir)}</td><td class="num">${d.files}</td><td class="num">${formatNumber(d.lines)}</td><td class="num">${formatNumber(d.codeLines)}</td><td class="num">${formatNumber(d.commentLines)}</td><td class="num">${cPct}%</td><td class="num">${formatBytes(d.sizeBytes)}</td><td>${escapeHtml(Array.from(d.languages).sort().join(", "))}</td></tr>`;
		}
		html += `</tbody></table></div></div>`;

		return html;
	}

	kpiCard(label, value, sub = "", tone = "") {
		const badgeCls = tone ? ` style="border-left: 3px solid ${tone === "error" ? "#f85149" : tone === "warn" ? "#d29922" : "#3fb950"}"` : "";
		return `<div class="analysis-kpi-card"${badgeCls}><span class="analysis-kpi-label">${escapeHtml(label)}</span><span class="analysis-kpi-value">${escapeHtml(value)}</span><span class="analysis-kpi-sub">${escapeHtml(sub)}</span></div>`;
	}

	bindRenderedEvents() {
		for (const btn of this.rootEl.querySelectorAll("[data-analysis-tab]")) {
			btn.addEventListener("click", () => {
				this.activeTab = btn.dataset.analysisTab;
				this.render();
			});
		}

		const filterInput = document.getElementById("analysis-filter-input");
		if (filterInput) {
			filterInput.addEventListener("input", () => {
				this.filterQuery = filterInput.value.trim().toLowerCase();
				const cursor = filterInput.selectionStart;
				this.render();
				const nextInput = document.getElementById("analysis-filter-input");
				if (nextInput) {
					nextInput.focus();
					if (Number.isFinite(cursor)) {
						nextInput.setSelectionRange(cursor, cursor);
					}
				}
			});
		}

		const refreshBtn = document.getElementById("analysis-refresh-btn");
		if (refreshBtn) {
			refreshBtn.addEventListener("click", () => {
				this.load(this.docsAudit ? this.docsAudit.docs : [], true);
			});
		}

		const copyReportBtn = document.getElementById("analysis-copy-report");
		if (copyReportBtn && this.docsAudit) {
			copyReportBtn.addEventListener("click", async () => {
				if (navigator.clipboard) {
					try {
						await navigator.clipboard.writeText(this.docsAudit.reportText);
						copyReportBtn.textContent = "Copied";
						setTimeout(() => { copyReportBtn.textContent = "Copy Report"; }, 1200);
					} catch {}
				}
			});
		}

		const dlReportBtn = document.getElementById("analysis-download-report");
		if (dlReportBtn && this.docsAudit) {
			dlReportBtn.addEventListener("click", () => {
				const blob = new Blob([this.docsAudit.reportText], { type: "text/plain;charset=utf-8" });
				const url = URL.createObjectURL(blob);
				const a = document.createElement("a");
				a.href = url;
				a.download = "documentation-audit-report.txt";
				document.body.appendChild(a);
				a.click();
				a.remove();
				URL.revokeObjectURL(url);
			});
		}

		for (const btn of this.rootEl.querySelectorAll("[data-open-doc]")) {
			btn.addEventListener("click", () => {
				if (this.onOpenDoc) {
					this.onOpenDoc(btn.dataset.openDoc);
				}
			});
		}

		for (const btn of this.rootEl.querySelectorAll("[data-dep-file]")) {
			btn.addEventListener("click", () => {
				if (this.onOpenDepFile) {
					this.onOpenDepFile(btn.dataset.depFile);
				}
			});
		}
	}
}
