import { escapeHtml } from "./markdown.js";

const LANG_ALIASES = {
	"c++": "cpp",
	cc: "cpp",
	cxx: "cpp",
	hpp: "cpp",
	hxx: "cpp",
	h: "cpp",
	c: "cpp",
	comp: "glsl",
	vert: "glsl",
	frag: "glsl",
	geom: "glsl",
	tesc: "glsl",
	tese: "glsl",
	hlsl: "glsl",
	cmakelists: "cmake",
	yml: "yaml",
	py: "python",
	pyw: "python",
	rs: "rust",
	js: "javascript",
	mjs: "javascript",
	cjs: "javascript",
	jsx: "javascript",
	ts: "javascript",
	tsx: "javascript",
	sh: "bash",
	zsh: "bash",
	shell: "bash",
	console: "bash",
	ps1: "powershell",
	pwsh: "powershell",
	bat: "batch",
	cmd: "batch",
	conf: "ini",
	cfg: "ini",
	toml: "ini",
	txt: "log",
	text: "log"
};

const C_FAMILY_KEYWORDS = new Set([
	"alignas", "alignof", "and", "asm", "auto", "bool", "break", "case", "catch", "char",
	"char8_t", "char16_t", "char32_t", "class", "co_await", "co_return", "co_yield", "concept",
	"const", "consteval", "constexpr", "constinit", "const_cast", "continue", "decltype",
	"default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export",
	"extern", "false", "float", "for", "friend", "goto", "if", "inline", "int", "long",
	"mutable", "namespace", "new", "noexcept", "not", "nullptr", "operator", "or", "private",
	"protected", "public", "register", "reinterpret_cast", "requires", "return", "short",
	"signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch",
	"template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid",
	"typename", "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while",
	"uniform", "layout", "in", "out", "inout", "buffer", "shared", "coherent", "readonly",
	"writeonly", "flat", "smooth", "noperspective", "discard", "precision", "highp",
	"mediump", "lowp", "location", "binding", "set", "push_constant", "local_size_x",
	"local_size_y", "local_size_z"
]);

const C_FAMILY_TYPES = new Set([
	"size_t", "ssize_t", "ptrdiff_t", "int8_t", "int16_t", "int32_t", "int64_t",
	"uint8_t", "uint16_t", "uint32_t", "uint64_t", "string", "vector", "array", "map",
	"unordered_map", "set", "span", "optional", "variant", "unique_ptr", "shared_ptr",
	"vec2", "vec3", "vec4", "dvec2", "dvec3", "dvec4", "ivec2", "ivec3", "ivec4",
	"uvec2", "uvec3", "uvec4", "bvec2", "bvec3", "bvec4", "mat2", "mat3", "mat4",
	"dmat2", "dmat3", "dmat4", "sampler2D", "sampler3D", "samplerCube", "image2D", "uint"
]);

const PYTHON_KEYWORDS = new Set([
	"False", "None", "True", "and", "as", "assert", "async", "await", "break", "class",
	"continue", "def", "del", "elif", "else", "except", "finally", "for", "from", "global",
	"if", "import", "in", "is", "lambda", "nonlocal", "not", "or", "pass", "raise",
	"return", "try", "while", "with", "yield"
]);

const JS_RUST_JAVA_KEYWORDS = new Set([
	"abstract", "as", "async", "await", "boolean", "break", "byte", "case", "catch", "char",
	"class", "const", "continue", "crate", "debugger", "default", "delete", "do", "double",
	"else", "enum", "export", "extends", "false", "final", "finally", "float", "fn", "for",
	"from", "function", "if", "impl", "implements", "import", "in", "instanceof", "int",
	"interface", "let", "long", "loop", "match", "mod", "mut", "new", "null", "package",
	"private", "protected", "pub", "public", "return", "self", "Self", "short", "static",
	"struct", "super", "switch", "this", "throw", "throws", "trait", "true", "try", "type",
	"typeof", "undefined", "use", "var", "void", "where", "while", "yield"
]);

const CMAKE_KEYWORDS = new Set([
	"cmake_minimum_required", "project", "set", "unset", "option", "if", "elseif", "else",
	"endif", "foreach", "endforeach", "while", "endwhile", "function", "endfunction",
	"macro", "endmacro", "return", "include", "find_package", "find_program", "find_path",
	"find_library", "add_executable", "add_library", "add_custom_target", "add_custom_command",
	"add_dependencies", "add_subdirectory", "target_link_libraries", "target_include_directories",
	"target_compile_definitions", "target_compile_options", "target_compile_features",
	"target_link_options", "set_target_properties", "install", "configure_file", "file",
	"string", "list", "message", "FetchContent_Declare", "FetchContent_MakeAvailable",
	"add_test", "enable_testing", "set_tests_properties"
]);

const SHELL_KEYWORDS = new Set([
	"if", "then", "else", "elif", "fi", "for", "in", "do", "done", "while", "until", "case",
	"esac", "function", "return", "export", "local", "echo", "exit", "set", "cd", "sudo",
	"apt", "dnf", "pacman", "brew", "cmake", "ctest", "cpack", "git", "param", "foreach",
	"try", "catch", "finally", "throw", "Write-Host", "Write-Error", "Write-Warning",
	"setlocal", "endlocal", "call"
]);

function span(cls, text) {
	return `<span class="${cls}">${escapeHtml(text)}</span>`;
}

function highlightPatternTokens(text, regex, classifier) {
	let out = "";
	let lastIndex = 0;
	let match = null;
	while ((match = regex.exec(text)) !== null) {
		if (match.index > lastIndex) {
			out += escapeHtml(text.slice(lastIndex, match.index));
		}
		out += classifier(match);
		lastIndex = regex.lastIndex;
	}
	if (lastIndex < text.length) {
		out += escapeHtml(text.slice(lastIndex));
	}
	return out;
}

function highlightCFamily(text) {
	const rx = /(\/\*[\s\S]*?\*\/|\/\/[^\r\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(^\s*#\s*[A-Za-z_][A-Za-z0-9_]*)|\b(0x[0-9A-Fa-f]+|\d+(?:\.\d+)?(?:[eE][+-]?\d+)?[uUlLfF]*)\b|\b([A-Za-z_][A-Za-z0-9_]*)\b/gm;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-string", m[2]); }
		if (m[3]) { return span("hljs-meta", m[3]); }
		if (m[4]) { return span("hljs-number", m[4]); }
		const word = m[5];
		if (C_FAMILY_KEYWORDS.has(word)) { return span("hljs-keyword", word); }
		if (C_FAMILY_TYPES.has(word)) { return span("hljs-type", word); }
		return escapeHtml(word);
	});
}

function highlightJson(text) {
	const rx = /("(?:\\.|[^"\\])*")(\s*:)?|\b(true|false|null)\b|(-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)\b/g;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) {
			if (m[2]) {
				return `${span("hljs-attr", m[1])}${escapeHtml(m[2])}`;
			}
			return span("hljs-string", m[1]);
		}
		if (m[3]) { return span("hljs-literal", m[3]); }
		if (m[4]) { return span("hljs-number", m[4]); }
		return escapeHtml(m[0]);
	});
}

function highlightYaml(text) {
	const rx = /(#[^\r\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(^[ \t-]*[A-Za-z0-9_.-]+)(?=\s*:)|\b(true|false|null|yes|no)\b|\b(-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)\b/gm;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-string", m[2]); }
		if (m[3]) { return span("hljs-attr", m[3]); }
		if (m[4]) { return span("hljs-literal", m[4]); }
		if (m[5]) { return span("hljs-number", m[5]); }
		return escapeHtml(m[0]);
	});
}

function highlightIni(text) {
	const rx = /([;#][^\r\n]*)|(\[[^\]\r\n]+\])|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(^[ \t]*[A-Za-z0-9_.-]+)(?=\s*=)|\b(true|false|on|off|yes|no)\b|\b(-?\d+(?:\.\d+)?)\b/gim;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-section", m[2]); }
		if (m[3]) { return span("hljs-string", m[3]); }
		if (m[4]) { return span("hljs-attr", m[4]); }
		if (m[5]) { return span("hljs-literal", m[5]); }
		if (m[6]) { return span("hljs-number", m[6]); }
		return escapeHtml(m[0]);
	});
}

function highlightPython(text) {
	const rx = /(#[^\r\n]*)|("""[\s\S]*?"""|'''[\s\S]*?'''|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(^\s*@[A-Za-z_][A-Za-z0-9_.]*)|\b(0x[0-9A-Fa-f]+|\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)\b|\b([A-Za-z_][A-Za-z0-9_]*)\b/gm;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-string", m[2]); }
		if (m[3]) { return span("hljs-meta", m[3]); }
		if (m[4]) { return span("hljs-number", m[4]); }
		const word = m[5];
		if (PYTHON_KEYWORDS.has(word)) { return span("hljs-keyword", word); }
		return escapeHtml(word);
	});
}

function highlightCmake(text) {
	const rx = /(#[^\r\n]*)|("(?:\\.|[^"\\])*")|(\$\{[^}\r\n]+\}|\$ENV\{[^}\r\n]+\}|\$<[^>\r\n]+>)|\b(ON|OFF|TRUE|FALSE|REQUIRED|PUBLIC|PRIVATE|INTERFACE|STATIC|SHARED|CACHE|FORCE|BOOL|STRING|PATH)\b|\b([A-Za-z_][A-Za-z0-9_]*)(?=\s*\()/gm;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-string", m[2]); }
		if (m[3]) { return span("hljs-variable", m[3]); }
		if (m[4]) { return span("hljs-literal", m[4]); }
		const fn = m[5];
		if (CMAKE_KEYWORDS.has(fn) || CMAKE_KEYWORDS.has(fn.toLowerCase())) {
			return span("hljs-keyword", fn);
		}
		return span("hljs-title", fn);
	});
}

function highlightShell(text, isBatch = false) {
	const rx = isBatch
		? /(^\s*(?:REM\b|::)[^\r\n]*)|("(?:\\.|[^"\\])*")|(%[A-Za-z0-9_~*-]+%|\$[A-Za-z_][A-Za-z0-9_]*)|\b([A-Za-z_][A-Za-z0-9_-]*)\b/gim
		: /(#[^\r\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(\$\{?[\w:]+\}?)|(\s--?[A-Za-z0-9_-]+)|\b([A-Za-z_][A-Za-z0-9_-]*)\b/gm;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-string", m[2]); }
		if (m[3]) { return span("hljs-variable", m[3]); }
		if (!isBatch && m[4]) { return span("hljs-attr", m[4]); }
		const word = isBatch ? m[4] : m[5];
		if (SHELL_KEYWORDS.has(word) || SHELL_KEYWORDS.has(word.toLowerCase())) {
			return span("hljs-keyword", word);
		}
		return escapeHtml(word);
	});
}

function highlightJsFamily(text) {
	const rx = /(\/\*[\s\S]*?\*\/|\/\/[^\r\n]*)|(`(?:\\.|[^`\\])*`|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|\b(0x[0-9A-Fa-f]+|\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)\b|\b([A-Za-z_][A-Za-z0-9_]*)\b/gm;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) { return span("hljs-comment", m[1]); }
		if (m[2]) { return span("hljs-string", m[2]); }
		if (m[3]) { return span("hljs-number", m[3]); }
		const word = m[4];
		if (JS_RUST_JAVA_KEYWORDS.has(word)) { return span("hljs-keyword", word); }
		return escapeHtml(word);
	});
}

function highlightLog(text) {
	const rx = /(\[(?:INFO|OK|SUCCESS|PASS|DEBUG|TRACE|WARN|WARNING|ERROR|FATAL|CRITICAL)\])|(\b\d{4}-\d{2}-\d{2}[T ]\d{2}:\d{2}:\d{2}(?:\.\d+)?Z?\b)|(\b\d+(?:\.\d+)?\b)/gi;
	return highlightPatternTokens(text, rx, (m) => {
		if (m[1]) {
			const upper = m[1].toUpperCase();
			if (upper.includes("ERROR") || upper.includes("FATAL") || upper.includes("CRITICAL")) {
				return span("hljs-keyword", m[1]);
			}
			if (upper.includes("WARN")) {
				return span("hljs-type", m[1]);
			}
			return span("hljs-meta", m[1]);
		}
		if (m[2]) { return span("hljs-comment", m[2]); }
		if (m[3]) { return span("hljs-number", m[3]); }
		return escapeHtml(m[0]);
	});
}

export function highlightCodeBlock(codeElement) {
	if (!codeElement) {
		return;
	}
	const rawText = codeElement.textContent || "";
	const langClass = Array.from(codeElement.classList).find((c) => c.startsWith("language-"));
	const rawLang = langClass ? langClass.slice(9).toLowerCase() : "";
	const lang = LANG_ALIASES[rawLang] || rawLang;

	let html = null;
	if (lang === "cpp" || lang === "glsl") {
		html = highlightCFamily(rawText);
	} else if (lang === "json") {
		html = highlightJson(rawText);
	} else if (lang === "yaml") {
		html = highlightYaml(rawText);
	} else if (lang === "ini") {
		html = highlightIni(rawText);
	} else if (lang === "python") {
		html = highlightPython(rawText);
	} else if (lang === "cmake") {
		html = highlightCmake(rawText);
	} else if (lang === "bash" || lang === "powershell") {
		html = highlightShell(rawText, false);
	} else if (lang === "batch") {
		html = highlightShell(rawText, true);
	} else if (lang === "javascript" || lang === "rust" || lang === "java") {
		html = highlightJsFamily(rawText);
	} else if (lang === "log") {
		html = highlightLog(rawText);
	}

	if (html !== null) {
		codeElement.classList.add("hljs");
		codeElement.innerHTML = html;
	}
}
