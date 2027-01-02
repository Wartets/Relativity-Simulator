import { escapeHtml, slugifyHeading } from "./markdown.js";

const BLOCK_SELECTOR = "p, li, td, th, h1, h2, h3, h4, h5, h6, blockquote, pre, dt, dd, figcaption, summary, .markdown-alert-title";
const SKIP_SELECTOR = ".katex, .code-copy-btn, .code-wrap-btn, .heading-anchor, script, style, .doc-search-hit";

export function normalizeSearchOptions(opts = {}) {
	return {
		caseSensitive: Boolean(opts.caseSensitive),
		wholeWord: Boolean(opts.wholeWord),
		regex: Boolean(opts.regex)
	};
}

function escapeRegExp(str) {
	return str.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
}

function parseQueryTerms(rawQuery) {
	const terms = [];
	const rx = /"([^"]+)"|(\S+)/g;
	let m = null;
	while ((m = rx.exec(rawQuery)) !== null) {
		const token = (m[1] !== undefined ? m[1] : m[2]).trim();
		if (token) {
			terms.push(token);
		}
	}
	return terms;
}

function buildTermRegex(term, options) {
	const flags = options.caseSensitive ? "gu" : "giu";
	const escaped = escapeRegExp(term);
	if (options.wholeWord) {
		return new RegExp(`(?<![\\p{L}\\p{N}_])${escaped}(?![\\p{L}\\p{N}_])`, flags);
	}
	return new RegExp(escaped, flags);
}

export function compileSearchQuery(rawQuery, rawOptions = {}) {
	const options = normalizeSearchOptions(rawOptions);
	const trimmed = String(rawQuery || "").trim();
	if (!trimmed) {
		return { valid: true, empty: true, options, raw: "", terms: [], regexes: [], error: "" };
	}

	if (options.regex) {
		try {
			const flags = options.caseSensitive ? "gu" : "giu";
			const rx = new RegExp(trimmed, flags);
			return { valid: true, empty: false, options, raw: trimmed, terms: [trimmed], regexes: [rx], error: "" };
		} catch (err) {
			return { valid: false, empty: false, options, raw: trimmed, terms: [], regexes: [], error: err.message || "Invalid regular expression" };
		}
	}

	const parsed = parseQueryTerms(trimmed);
	const seen = new Set();
	const terms = [];
	for (const t of parsed) {
		const key = options.caseSensitive ? t : t.toLowerCase();
		if (!seen.has(key)) {
			seen.add(key);
			terms.push(t);
		}
	}
	const regexes = terms.map((t) => buildTermRegex(t, options));
	return { valid: true, empty: false, options, raw: trimmed, terms, regexes, error: "" };
}

export function findMatchRanges(text, compiled) {
	if (!text || !compiled || !compiled.valid || compiled.empty) {
		return [];
	}
	const rawRanges = [];
	for (const rx of compiled.regexes) {
		rx.lastIndex = 0;
		let m = null;
		while ((m = rx.exec(text)) !== null) {
			const len = m[0].length;
			if (len === 0) {
				rx.lastIndex += 1;
				if (rx.lastIndex > text.length) {
					break;
				}
				continue;
			}
			rawRanges.push({ start: m.index, end: m.index + len });
		}
	}
	if (rawRanges.length === 0) {
		return [];
	}
	rawRanges.sort((a, b) => a.start - b.start || b.end - a.end);
	const merged = [rawRanges[0]];
	for (let i = 1; i < rawRanges.length; i += 1) {
		const prev = merged[merged.length - 1];
		const cur = rawRanges[i];
		if (cur.start < prev.end) {
			if (cur.end > prev.end) {
				prev.end = cur.end;
			}
		} else {
			merged.push(cur);
		}
	}
	return merged;
}

function stripInlineMarkdown(line) {
	return String(line || "")
		.replace(/!\[([^\]]*)\]\([^)]*\)/g, "$1")
		.replace(/\[([^\]]+)\]\([^)]*\)/g, "$1")
		.replace(/`([^`]*)`/g, "$1")
		.replace(/(\*\*|__|\*|_|~~)/g, "")
		.replace(/<[^>]+>/g, " ")
		.replace(/\s+/g, " ")
		.trim();
}

function buildSnippetHtml(plainText, compiled) {
	const text = String(plainText || "").trim();
	const ranges = findMatchRanges(text, compiled);
	if (ranges.length === 0) {
		return escapeHtml(text.slice(0, 120));
	}
	const first = ranges[0];
	const winStart = Math.max(0, first.start - 32);
	const winEnd = Math.min(text.length, Math.max(first.end + 64, winStart + 120));
	const prefix = winStart > 0 ? "..." : "";
	const suffix = winEnd < text.length ? "..." : "";

	let out = prefix;
	let cursor = winStart;
	for (const r of ranges) {
		if (r.end <= winStart) {
			continue;
		}
		if (r.start >= winEnd) {
			break;
		}
		const s = Math.max(r.start, winStart);
		const e = Math.min(r.end, winEnd);
		if (s > cursor) {
			out += escapeHtml(text.slice(cursor, s));
		}
		out += `<mark>${escapeHtml(text.slice(s, e))}</mark>`;
		cursor = e;
	}
	if (cursor < winEnd) {
		out += escapeHtml(text.slice(cursor, winEnd));
	}
	return out + suffix;
}

function lineMatchesAllTerms(text, compiled) {
	if (!text || !compiled || !compiled.valid || compiled.empty) {
		return false;
	}
	for (const rx of compiled.regexes) {
		rx.lastIndex = 0;
		if (!rx.test(text)) {
			return false;
		}
	}
	return true;
}

export async function searchDocuments(docsList, fetchDocFn, rawQuery, rawOptions = {}, scope = { mode: "all", currentDocPath: "" }) {
	const compiled = compileSearchQuery(rawQuery, rawOptions);
	if (!compiled.valid || compiled.empty) {
		return {
			valid: compiled.valid,
			error: compiled.error,
			totalHits: 0,
			totalDocs: 0,
			groups: []
		};
	}

	const list = Array.isArray(docsList) ? docsList : [];
	let targetDocs = list;
	if (scope && scope.mode === "current" && scope.currentDocPath) {
		targetDocs = list.filter((d) => d.path === scope.currentDocPath);
	} else if (scope && scope.mode === "group" && scope.currentDocPath) {
		const cur = list.find((d) => d.path === scope.currentDocPath);
		if (cur) {
			targetDocs = list.filter((d) => d.group === cur.group);
		}
	}

	const titlesOnly = Boolean(scope && scope.mode === "titles");
	const groups = [];
	let totalHits = 0;

	await Promise.allSettled(targetDocs.map(async (doc) => {
		const hits = [];
		let docScore = 0;

		const titleMatches = lineMatchesAllTerms(doc.title, compiled);
		const pathMatches = lineMatchesAllTerms(doc.path, compiled);
		if (titleMatches || pathMatches) {
			const score = titleMatches ? 120 : 80;
			docScore = Math.max(docScore, score);
			hits.push({
				line: 1,
				kind: "title",
				sectionText: doc.title,
				sectionSlug: "",
				occurrenceInSection: 0,
				plainText: titleMatches ? doc.title : doc.path,
				snippetHtml: buildSnippetHtml(titleMatches ? doc.title : doc.path, compiled),
				score
			});
		}

		let raw = "";
		try {
			raw = await fetchDocFn(doc.path);
		} catch {
			if (hits.length > 0) {
				totalHits += hits.length;
				groups.push({ doc, hits, maxScore: docScore });
			}
			return;
		}

		const lines = String(raw || "").split(/\r?\n/);
		const isMd = doc.path.toLowerCase().endsWith(".md");
		const slugCounts = new Map();
		const sectionMatchCounts = new Map();
		let currentSectionText = "";
		let currentSectionSlug = "";
		let inFence = false;
		let fenceChar = "";
		let fenceLen = 0;

		for (let i = 0; i < lines.length; i += 1) {
			const rawLine = lines[i];
			let kind = "body";
			let isHeading = false;

			if (isMd) {
				const fenceMatch = rawLine.match(/^\s*(`{3,}|~{3,})/);
				if (fenceMatch) {
					const ch = fenceMatch[1][0];
					const len = fenceMatch[1].length;
					if (!inFence) {
						inFence = true;
						fenceChar = ch;
						fenceLen = len;
					} else if (ch === fenceChar && len >= fenceLen && /^\s*(`+|~+)\s*$/.test(rawLine)) {
						inFence = false;
					}
					continue;
				}
				if (inFence) {
					kind = "code";
				} else {
					const hMatch = rawLine.match(/^\s{0,3}(#{1,6})\s+(.+?)\s*#*\s*$/);
					if (hMatch) {
						const hText = hMatch[2].trim();
						let base = slugifyHeading(hText);
						if (!base) {
							base = `section-${slugCounts.size + 1}`;
						}
						const count = slugCounts.get(base) || 0;
						slugCounts.set(base, count + 1);
						currentSectionSlug = count > 0 ? `${base}-${count}` : base;
						currentSectionText = hText;
						kind = "heading";
						isHeading = true;
					}
				}
			}

			if (titlesOnly && !isHeading) {
				continue;
			}

			const plainLine = kind === "code" ? rawLine.trim() : stripInlineMarkdown(rawLine);
			if (!plainLine) {
				continue;
			}

			const ranges = findMatchRanges(plainLine, compiled);
			if (ranges.length === 0) {
				continue;
			}

			const secKey = currentSectionSlug.toLowerCase();
			const prevSecCount = sectionMatchCounts.get(secKey) || 0;
			const allTermsInLine = lineMatchesAllTerms(plainLine, compiled);
			if (!allTermsInLine && compiled.terms.length > 1) {
				sectionMatchCounts.set(secKey, prevSecCount + ranges.length);
				continue;
			}

			let score = kind === "heading" ? 60 : (kind === "code" ? 8 : 20);
			if (allTermsInLine) {
				score += 25;
			}
			if (!compiled.options.regex && plainLine.toLowerCase().includes(compiled.raw.toLowerCase())) {
				score += 20;
			}
			docScore = Math.max(docScore, score);

			hits.push({
				line: i + 1,
				kind,
				sectionText: currentSectionText,
				sectionSlug: currentSectionSlug,
				occurrenceInSection: prevSecCount,
				plainText: plainLine,
				snippetHtml: buildSnippetHtml(plainLine, compiled),
				score
			});
			sectionMatchCounts.set(secKey, prevSecCount + ranges.length);
		}

		if (hits.length > 0) {
			hits.sort((a, b) => b.score - a.score || a.line - b.line);
			const cappedHits = hits.slice(0, 25);
			totalHits += hits.length;
			groups.push({ doc, hits: cappedHits, totalDocHits: hits.length, maxScore: docScore });
		}
	}));

	groups.sort((a, b) => b.maxScore - a.maxScore || (b.totalDocHits || b.hits.length) - (a.totalDocHits || a.hits.length) || a.doc.path.localeCompare(b.doc.path));

	return {
		valid: true,
		error: "",
		totalHits,
		totalDocs: groups.length,
		groups
	};
}

export function clearDocumentHighlights(container) {
	if (!container) {
		return;
	}
	const marks = container.querySelectorAll("mark.doc-search-hit");
	for (const mark of marks) {
		const parent = mark.parentNode;
		if (parent) {
			parent.replaceChild(document.createTextNode(mark.textContent), mark);
			parent.normalize();
		}
	}
}

function resolveSectionIdForElement(container, el) {
	if (!el || !container) {
		return "";
	}
	const headingSelf = el.closest("h1[id], h2[id], h3[id], h4[id], h5[id], h6[id]");
	if (headingSelf) {
		return headingSelf.id;
	}
	const headings = container.querySelectorAll("h1[id], h2[id], h3[id], h4[id], h5[id], h6[id]");
	let lastId = "";
	for (const h of headings) {
		const rel = h.compareDocumentPosition(el);
		if ((rel & Node.DOCUMENT_POSITION_FOLLOWING) !== 0) {
			lastId = h.id;
		} else {
			break;
		}
	}
	return lastId;
}

export function highlightDocumentContent(container, rawQuery, rawOptions = {}) {
	clearDocumentHighlights(container);
	const compiled = compileSearchQuery(rawQuery, rawOptions);
	if (!compiled.valid) {
		return { valid: false, error: compiled.error, hits: [] };
	}
	if (compiled.empty || !container) {
		return { valid: true, error: "", hits: [] };
	}

	const walker = document.createTreeWalker(container, NodeFilter.SHOW_TEXT, {
		acceptNode(node) {
			if (!node.nodeValue || !node.nodeValue.length) {
				return NodeFilter.FILTER_REJECT;
			}
			const parent = node.parentElement;
			if (!parent || parent.closest(SKIP_SELECTOR)) {
				return NodeFilter.FILTER_REJECT;
			}
			return NodeFilter.FILTER_ACCEPT;
		}
	});

	const blockGroups = [];
	let currentBlockEl = null;
	let currentNodes = [];
	let currentNode = null;
	while ((currentNode = walker.nextNode()) !== null) {
		const parentEl = currentNode.parentElement;
		const blockEl = (parentEl && parentEl.closest(BLOCK_SELECTOR)) || container;
		if (blockEl !== currentBlockEl) {
			if (currentNodes.length > 0) {
				blockGroups.push({ blockEl: currentBlockEl, nodes: currentNodes });
			}
			currentBlockEl = blockEl;
			currentNodes = [currentNode];
		} else {
			currentNodes.push(currentNode);
		}
	}
	if (currentNodes.length > 0) {
		blockGroups.push({ blockEl: currentBlockEl, nodes: currentNodes });
	}

	const hits = [];
	const nodeSlices = new Map();

	for (const group of blockGroups) {
		let fullText = "";
		const segments = [];
		for (const node of group.nodes) {
			const val = node.nodeValue;
			const startInBlock = fullText.length;
			fullText += val;
			segments.push({ node, start: startInBlock, end: fullText.length });
		}
		if (!fullText.trim()) {
			continue;
		}

		const ranges = findMatchRanges(fullText, compiled);
		if (ranges.length === 0) {
			continue;
		}

		const sectionId = resolveSectionIdForElement(container, group.blockEl);
		for (const r of ranges) {
			const hitId = hits.length;
			const hitEntry = {
				hitId,
				marks: [],
				sectionId,
				text: fullText.slice(r.start, r.end)
			};
			hits.push(hitEntry);

			for (const seg of segments) {
				if (seg.end <= r.start) {
					continue;
				}
				if (seg.start >= r.end) {
					break;
				}
				const localStart = Math.max(0, r.start - seg.start);
				const localEnd = Math.min(seg.end - seg.start, r.end - seg.start);
				if (localEnd <= localStart) {
					continue;
				}
				let list = nodeSlices.get(seg.node);
				if (!list) {
					list = [];
					nodeSlices.set(seg.node, list);
				}
				list.push({ localStart, localEnd, hitId });
			}
		}
	}

	for (const [textNode, slices] of nodeSlices.entries()) {
		slices.sort((a, b) => a.localStart - b.localStart);
		const text = textNode.nodeValue;
		const frag = document.createDocumentFragment();
		let cursor = 0;
		for (const s of slices) {
			if (s.localStart > cursor) {
				frag.appendChild(document.createTextNode(text.slice(cursor, s.localStart)));
			}
			const mark = document.createElement("mark");
			mark.className = "doc-search-hit";
			mark.dataset.hitId = String(s.hitId);
			mark.textContent = text.slice(s.localStart, s.localEnd);
			frag.appendChild(mark);
			hits[s.hitId].marks.push(mark);
			cursor = s.localEnd;
		}
		if (cursor < text.length) {
			frag.appendChild(document.createTextNode(text.slice(cursor)));
		}
		if (textNode.parentNode) {
			textNode.parentNode.replaceChild(frag, textNode);
		}
	}

	return { valid: true, error: "", hits };
}

export function findBestHitIndex(hits, target) {
	if (!hits || hits.length === 0 || !target) {
		return 0;
	}
	const targetSlug = String(target.sectionSlug || "").toLowerCase();
	if (targetSlug) {
		const sectionHits = [];
		for (let i = 0; i < hits.length; i += 1) {
			if (String(hits[i].sectionId || "").toLowerCase() === targetSlug) {
				sectionHits.push(i);
			}
		}
		if (sectionHits.length > 0) {
			const occ = Number(target.occurrenceInSection);
			if (Number.isInteger(occ) && occ >= 0 && occ < sectionHits.length) {
				return sectionHits[occ];
			}
			return sectionHits[0];
		}
	}
	return 0;
}
