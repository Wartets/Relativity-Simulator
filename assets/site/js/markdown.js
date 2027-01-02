import { highlightCodeBlock } from "./syntaxHighlighter.js";

export function normalizePath(path) {
	const parts = String(path || "").replace(/\\/g, "/").split("/");
	const stack = [];
	for (const part of parts) {
		if (!part || part === ".") {
			continue;
		}
		if (part === "..") {
			if (stack.length > 0) {
				stack.pop();
			}
		} else {
			stack.push(part);
		}
	}
	return stack.join("/");
}

export function resolveRelativePath(currentDocPath, targetPath) {
	if (!targetPath) {
		return "";
	}
	if (/^(?:https?:|mailto:|tel:|data:|#)/i.test(targetPath)) {
		return targetPath;
	}
	if (targetPath.startsWith("/")) {
		return normalizePath(targetPath.slice(1));
	}
	const dir = currentDocPath.includes("/")
		? currentDocPath.slice(0, currentDocPath.lastIndexOf("/"))
		: "";
	return normalizePath(dir ? `${dir}/${targetPath}` : targetPath);
}

export function slugifyHeading(text) {
	return String(text || "")
		.toLowerCase()
		.trim()
		.replace(/<[^>]*>/g, "")
		.replace(/[^\p{L}\p{N}\s-]/gu, "")
		.replace(/\s+/g, "-")
		.replace(/-+/g, "-")
		.replace(/^-|-$/g, "");
}

function protectMathBlocks(markdown) {
	const tokens = [];
	const pushToken = (tex, displayMode) => {
		const id = `KATEXPLACEHOLDERTOKEN${tokens.length}ENDTOKEN`;
		tokens.push({ id, tex, displayMode });
		return id;
	};

	const codeProtected = [];
	let text = String(markdown || "");

	text = text.replace(/```[\s\S]*?```|~~~[\s\S]*?~~~/g, (match) => {
		const id = `CODEBLOCKPLACEHOLDER${codeProtected.length}END`;
		codeProtected.push({ id, value: match });
		return id;
	});

	text = text.replace(/`[^`\n]+`/g, (match) => {
		const id = `CODEBLOCKPLACEHOLDER${codeProtected.length}END`;
		codeProtected.push({ id, value: match });
		return id;
	});

	text = text.replace(/\\begin\{(equation\*?|align\*?|gather\*?|multline\*?|eqnarray\*?)\}([\s\S]*?)\\end\{\1\}/g, (match) => {
		return pushToken(match, true);
	});

	text = text.replace(/\$\$([\s\S]*?)\$\$/g, (_, tex) => {
		return pushToken(tex.trim(), true);
	});

	text = text.replace(/\\\[([\s\S]*?)\\\]/g, (_, tex) => {
		return pushToken(tex.trim(), true);
	});

	text = text.replace(/\\\(([\s\S]*?)\\\)/g, (_, tex) => {
		return pushToken(tex.trim(), false);
	});

	text = text.replace(/(^|[^\\$])\$([^\n$]+?)\$(?!\d)/g, (match, prefix, tex) => {
		if (tex.endsWith("\\")) {
			return match;
		}
		return `${prefix}${pushToken(tex.trim(), false)}`;
	});

	for (let i = codeProtected.length - 1; i >= 0; i -= 1) {
		text = text.replace(codeProtected[i].id, () => codeProtected[i].value);
	}

	return { text, tokens };
}

function renderKatexToken(token) {
	if (!window.katex) {
		return `<code>${escapeHtml(token.tex)}</code>`;
	}
	try {
		return window.katex.renderToString(token.tex, {
			displayMode: token.displayMode,
			output: "html",
			throwOnError: false,
			strict: false,
			trust: true,
			errorColor: "inherit",
			macros: {
				"\\dd": "\\mathrm{d}",
				"\\dv": "\\frac{\\mathrm{d}#1}{\\mathrm{d}#2}",
				"\\pdv": "\\frac{\\partial #1}{\\partial #2}",
				"\\bm": "\\boldsymbol{#1}",
				"\\ket": "|#1\\rangle",
				"\\bra": "\\langle #1|"
			}
		});
	} catch {
		return `<code>${escapeHtml(token.tex)}</code>`;
	}
}

const DEFERRED_MATH_THRESHOLD = 80;

function restoreMathBlocks(html, tokens) {
	if (tokens.length === 0) {
		return html;
	}
	if (tokens.length > DEFERRED_MATH_THRESHOLD) {
		return html.replace(/KATEXPLACEHOLDERTOKEN(\d+)ENDTOKEN/g, (_, idxStr) => {
			const idx = Number(idxStr);
			const token = tokens[idx];
			if (!token) {
				return "";
			}
			const tag = token.displayMode ? "div" : "span";
			return `<${tag} class="katex-deferred" data-katex-idx="${idx}"><code>${escapeHtml(token.tex)}</code></${tag}>`;
		});
	}
	return html.replace(/KATEXPLACEHOLDERTOKEN(\d+)ENDTOKEN/g, (_, idxStr) => {
		const token = tokens[Number(idxStr)];
		return token ? renderKatexToken(token) : "";
	});
}

export function hydrateDeferredMath(container, tokens, isCancelled) {
	if (!container || !tokens || tokens.length <= DEFERRED_MATH_THRESHOLD) {
		return;
	}
	const placeholders = Array.from(container.querySelectorAll(".katex-deferred"));
	if (placeholders.length === 0) {
		return;
	}
	let cursor = 0;
	const frameBudgetMs = 8;
	function processBatch() {
		if (isCancelled && isCancelled()) {
			return;
		}
		const start = performance.now();
		while (cursor < placeholders.length && (performance.now() - start) < frameBudgetMs) {
			const el = placeholders[cursor];
			const idx = Number(el.dataset.katexIdx);
			const token = tokens[idx];
			if (token) {
				el.outerHTML = renderKatexToken(token);
			}
			cursor += 1;
		}
		if (cursor < placeholders.length) {
			requestAnimationFrame(processBatch);
		}
	}
	requestAnimationFrame(processBatch);
}

export function escapeHtml(str) {
	return String(str || "")
		.replace(/&/g, "&amp;")
		.replace(/</g, "&lt;")
		.replace(/>/g, "&gt;")
		.replace(/"/g, "&quot;")
		.replace(/'/g, "&#39;");
}

const renderedDocCache = new Map();

export function renderMarkdownDocument(rawMarkdown, currentDocPath, repoBaseUrl = "") {
	const cacheKey = `${currentDocPath}::${rawMarkdown.length}::${repoBaseUrl}`;
	if (renderedDocCache.has(cacheKey)) {
		return renderedDocCache.get(cacheKey);
	}

	const lowerDoc = String(currentDocPath || "").toLowerCase();
	const docBase = lowerDoc.split("/").pop();
	const wordMatches = String(rawMarkdown || "").match(/\S+/g);
	const wordCount = wordMatches ? wordMatches.length : 0;
	const readingMinutes = wordCount > 0 ? Math.max(1, Math.ceil(wordCount / 220)) : 0;

	if (lowerDoc.endsWith(".txt") || docBase === "license" || docBase === "licence") {
		const plainResult = {
			html: `<pre class="plain-text-doc">${escapeHtml(rawMarkdown)}</pre>`,
			toc: [],
			tokens: [],
			stats: {
				wordCount,
				readingMinutes,
				equationCount: 0
			}
		};
		renderedDocCache.set(cacheKey, plainResult);
		return plainResult;
	}

	const { text, tokens } = protectMathBlocks(rawMarkdown);
	let html = "";

	if (window.marked) {
		window.marked.setOptions({
			gfm: true,
			breaks: false
		});
		html = window.marked.parse(text);
	} else {
		const lines = String(text || "").split(/\r?\n/);
		const out = [];
		let inCode = false;
		let inList = false;
		const formatInline = (s) => escapeHtml(s)
			.replace(/`([^`]+)`/g, "<code>$1</code>")
			.replace(/\[([^\]]+)\]\(([^)]+)\)/g, '<a href="$2">$1</a>')
			.replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>")
			.replace(/\*([^*]+)\*/g, "<em>$1</em>");
		for (const line of lines) {
			if (/^\s*```/.test(line)) {
				if (inList) {
					out.push("</ul>");
					inList = false;
				}
				if (!inCode) {
					out.push("<pre><code>");
					inCode = true;
				} else {
					out.push("</code></pre>");
					inCode = false;
				}
				continue;
			}
			if (inCode) {
				out.push(`${escapeHtml(line)}\n`);
				continue;
			}
			const h = line.match(/^\s*(#{1,6})\s+(.+)$/);
			if (h) {
				if (inList) {
					out.push("</ul>");
					inList = false;
				}
				const lvl = h[1].length;
				out.push(`<h${lvl}>${formatInline(h[2])}</h${lvl}>`);
				continue;
			}
			const li = line.match(/^\s*[-*+]\s+(.+)$/);
			if (li) {
				if (!inList) {
					out.push("<ul>");
					inList = true;
				}
				out.push(`<li>${formatInline(li[1])}</li>`);
				continue;
			}
			if (inList) {
				out.push("</ul>");
				inList = false;
			}
			if (!line.trim()) {
				continue;
			}
			out.push(`<p>${formatInline(line)}</p>`);
		}
		if (inCode) {
			out.push("</code></pre>");
		}
		if (inList) {
			out.push("</ul>");
		}
		html = out.join("\n");
	}

	html = restoreMathBlocks(html, tokens);

	const container = document.createElement("div");
	container.innerHTML = html;

	const toc = [];
	const slugCounts = new Map();
	const headings = container.querySelectorAll("h1, h2, h3, h4, h5, h6");
	for (const heading of headings) {
		const level = Number(heading.tagName.slice(1));
		const headingText = heading.textContent.trim();
		let baseSlug = slugifyHeading(headingText);
		if (!baseSlug) {
			baseSlug = `section-${toc.length + 1}`;
		}
		const count = slugCounts.get(baseSlug) || 0;
		slugCounts.set(baseSlug, count + 1);
		const finalSlug = count > 0 ? `${baseSlug}-${count}` : baseSlug;
		heading.id = finalSlug;

		const anchor = document.createElement("a");
		anchor.className = "heading-anchor";
		anchor.href = `#doc=${encodeURIComponent(currentDocPath)}&section=${encodeURIComponent(finalSlug)}`;
		anchor.dataset.docPath = currentDocPath;
		anchor.dataset.section = finalSlug;
		anchor.setAttribute("aria-label", `Link to ${headingText}`);
		anchor.textContent = "#";
		heading.appendChild(anchor);

		if (level <= 4) {
			toc.push({
				level,
				id: finalSlug,
				text: headingText
			});
		}
	}

	const isBadgeSrc = (url) => /\/badge\.svg(?:[?#]|$)|\/badges\/|img\.shields\.io|badgen\.net/i.test(String(url || ""));

	const images = container.querySelectorAll("img");
	for (const img of images) {
		const rawSrc = img.getAttribute("src") || "";
		const resolvedSrc = rawSrc && !/^(?:https?:|data:)/i.test(rawSrc)
			? resolveRelativePath(currentDocPath, rawSrc)
			: rawSrc;
		const cleanPath = resolvedSrc.split("?")[0].split("#")[0].toLowerCase();
		if (cleanPath.endsWith(".mp4") || cleanPath.endsWith(".webm")) {
			const video = document.createElement("video");
			video.controls = true;
			video.loop = true;
			video.playsInline = true;
			video.preload = "metadata";
			video.src = resolvedSrc;
			const altText = img.getAttribute("alt");
			if (altText) {
				video.setAttribute("aria-label", altText);
				video.title = altText;
			}
			img.replaceWith(video);
			continue;
		}
		if (resolvedSrc) {
			img.setAttribute("src", resolvedSrc);
		}
		if (isBadgeSrc(resolvedSrc)) {
			img.classList.add("md-badge");
			const parentLink = img.closest("a");
			if (parentLink) {
				parentLink.classList.add("md-badge-link");
			}
		} else {
			img.setAttribute("loading", "lazy");
		}
		img.setAttribute("decoding", "async");
	}

	const paragraphs = container.querySelectorAll("p");
	for (const p of paragraphs) {
		const hasBadge = Boolean(p.querySelector("img.md-badge"));
		if (!hasBadge) {
			continue;
		}
		const onlyBadges = Array.from(p.childNodes).every((node) => {
			if (node.nodeType === Node.TEXT_NODE) {
				return node.textContent.trim() === "";
			}
			if (node.nodeType === Node.ELEMENT_NODE) {
				return node.matches("img.md-badge, a.md-badge-link, br");
			}
			return false;
		});
		if (onlyBadges) {
			p.classList.add("md-badge-row");
		}
	}

	const videos = container.querySelectorAll("video");
	for (const video of videos) {
		video.controls = true;
		video.loop = true;
		video.playsInline = true;
		if (!video.getAttribute("preload")) {
			video.setAttribute("preload", "metadata");
		}
		const vSrc = video.getAttribute("src");
		if (vSrc && !/^(?:https?:|data:)/i.test(vSrc)) {
			video.setAttribute("src", resolveRelativePath(currentDocPath, vSrc));
		}
		const sources = video.querySelectorAll("source");
		for (const sourceEl of sources) {
			const sSrc = sourceEl.getAttribute("src");
			if (sSrc && !/^(?:https?:|data:)/i.test(sSrc)) {
				sourceEl.setAttribute("src", resolveRelativePath(currentDocPath, sSrc));
			}
		}
	}

	const validIds = new Set();
	for (const el of container.querySelectorAll("[id]")) {
		validIds.add(el.id.toLowerCase());
	}

	const selfSiteBases = [];
	try {
		const currentBase = new URL("./", window.location.href);
		selfSiteBases.push(`${currentBase.origin}${currentBase.pathname.replace(/\/+$/, "")}`.toLowerCase());
	} catch {}
	const canonicalLink = typeof document !== "undefined" ? document.querySelector('link[rel="canonical"]') : null;
	if (canonicalLink && canonicalLink.href) {
		try {
			const cUrl = new URL(canonicalLink.href);
			selfSiteBases.push(`${cUrl.origin}${cUrl.pathname.replace(/\/+$/, "")}`.toLowerCase());
		} catch {}
	}
	const repoMatch = String(repoBaseUrl || "").match(/github\.com\/([^/]+)\/([^/]+)/i);
	if (repoMatch) {
		const owner = repoMatch[1].toLowerCase();
		const repo = repoMatch[2].replace(/\.git$/i, "").toLowerCase();
		selfSiteBases.push(`https://${owner}.github.io/${repo}`);
	}

	const normalizedRepoBase = String(repoBaseUrl || "").replace(/\/+$/, "").toLowerCase();
	const links = container.querySelectorAll("a");
	for (const link of links) {
		if (link.classList.contains("heading-anchor")) {
			continue;
		}
		const hrefAttr = link.getAttribute("href");
		if (!hrefAttr) {
			continue;
		}
		if (/^https?:/i.test(hrefAttr)) {
			try {
				const parsed = new URL(hrefAttr, window.location.href);
				const targetBase = `${parsed.origin}${parsed.pathname.replace(/\/+$/, "")}`.toLowerCase();
				if (selfSiteBases.includes(targetBase)) {
					const targetHash = parsed.hash || "#doc=README.md";
					link.removeAttribute("target");
					link.removeAttribute("rel");
					link.setAttribute("href", targetHash);
					if (targetHash.startsWith("#doc=")) {
						const params = new URLSearchParams(targetHash.slice(1));
						const docParam = params.get("doc");
						const secParam = params.get("section") || "";
						if (docParam) {
							link.dataset.docPath = normalizePath(docParam);
						}
						if (secParam) {
							link.dataset.section = secParam;
						}
					} else if (targetHash.startsWith("#view=")) {
						link.dataset.internalHash = targetHash;
					}
					continue;
				}
			} catch {}
		}
		if (/^(?:https?:|mailto:|tel:)/i.test(hrefAttr)) {
			link.setAttribute("target", "_blank");
			link.setAttribute("rel", "noopener noreferrer");
			const lowerHref = hrefAttr.toLowerCase();
			const isInsideRepo = normalizedRepoBase && lowerHref.startsWith(normalizedRepoBase);
			if (!isInsideRepo && !link.classList.contains("md-badge-link")) {
				link.classList.add("is-external-link");
				link.title = link.title ? `${link.title} (External link)` : "External link outside repository";
			}
			continue;
		}
		if (hrefAttr.startsWith("#")) {
			const targetSec = decodeURIComponent(hrefAttr.slice(1)).toLowerCase();
			link.dataset.section = hrefAttr.slice(1);
			if (targetSec && !validIds.has(targetSec)) {
				link.classList.add("is-broken-anchor");
				link.title = "Broken internal anchor";
			}
			continue;
		}
		const [pathPart, hashPart] = hrefAttr.split("#");
		const resolved = resolveRelativePath(currentDocPath, pathPart);
		const lowerResolved = resolved.toLowerCase();
		const baseResolved = lowerResolved.split("/").pop();
		if (lowerResolved.endsWith(".md") || lowerResolved.endsWith(".txt") || baseResolved === "license" || baseResolved === "licence") {
			link.dataset.docPath = resolved;
			if (hashPart) {
				link.dataset.section = hashPart;
			}
			link.setAttribute("href", `#doc=${encodeURIComponent(resolved)}${hashPart ? `&section=${encodeURIComponent(hashPart)}` : ""}`);
		} else {
			link.setAttribute("href", resolved);
			link.setAttribute("target", "_blank");
			link.setAttribute("rel", "noopener noreferrer");
		}
	}

	const alertTitles = {
		note: "Note",
		tip: "Tip",
		important: "Important",
		warning: "Warning",
		caution: "Caution"
	};
	const blockquotes = container.querySelectorAll("blockquote");
	for (const bq of blockquotes) {
		const firstParagraph = bq.querySelector(":scope > p");
		if (!firstParagraph) {
			continue;
		}
		const match = firstParagraph.innerHTML.match(/^\s*\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\](?:\s*<br\s*\/?>|\s+)?/i);
		if (!match) {
			continue;
		}
		const kind = match[1].toLowerCase();
		firstParagraph.innerHTML = firstParagraph.innerHTML.slice(match[0].length);
		if (!firstParagraph.textContent.trim() && !firstParagraph.querySelector("*")) {
			firstParagraph.remove();
		}
		const alertDiv = document.createElement("div");
		alertDiv.className = `markdown-alert markdown-alert-${kind}`;
		const titleEl = document.createElement("p");
		titleEl.className = "markdown-alert-title";
		titleEl.textContent = alertTitles[kind] || kind;
		alertDiv.appendChild(titleEl);
		while (bq.firstChild) {
			alertDiv.appendChild(bq.firstChild);
		}
		bq.replaceWith(alertDiv);
	}

	const tableElements = container.querySelectorAll("table");
	for (const table of tableElements) {
		const tableWrap = document.createElement("div");
		tableWrap.className = "table-scroll-wrap";
		table.parentNode.insertBefore(tableWrap, table);
		tableWrap.appendChild(table);
	}

	const preElements = container.querySelectorAll("pre");
	for (const pre of preElements) {
		const codeEl = pre.querySelector("code");
		if (codeEl) {
			highlightCodeBlock(codeEl);
		}
		const wrap = document.createElement("div");
		wrap.className = "code-block-wrap";
		pre.parentNode.insertBefore(wrap, pre);
		wrap.appendChild(pre);
		const actions = document.createElement("div");
		actions.className = "code-block-actions";
		const wrapBtn = document.createElement("button");
		wrapBtn.type = "button";
		wrapBtn.className = "code-wrap-btn";
		wrapBtn.setAttribute("aria-label", "Toggle line wrapping");
		wrapBtn.setAttribute("aria-pressed", "false");
		wrapBtn.textContent = "Wrap";
		const copyBtn = document.createElement("button");
		copyBtn.type = "button";
		copyBtn.className = "code-copy-btn";
		copyBtn.setAttribute("aria-label", "Copy code");
		copyBtn.textContent = "Copy";
		actions.appendChild(wrapBtn);
		actions.appendChild(copyBtn);
		wrap.appendChild(actions);
	}

	const result = {
		html: container.innerHTML,
		toc,
		tokens,
		stats: {
			wordCount,
			readingMinutes,
			equationCount: tokens.length
		}
	};
	renderedDocCache.set(cacheKey, result);
	return result;
}
