const SVG_NS_ATTRS = 'viewBox="0 0 16 16" aria-hidden="true"';

const ICON_REGISTRY = {
	download: {
		attrs: 'fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"',
		body: '<path d="M8 2v8"></path><path d="M4.5 7.5L8 11l3.5-3.5"></path><path d="M2.5 13.5h11"></path>'
	},
	external: {
		attrs: 'fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"',
		body: '<path d="M6 3H3v10h10v-3"></path><path d="M9 2h5v5"></path><path d="M14 2L7 9"></path>'
	},
	github: {
		attrs: 'fill="currentColor"',
		body: '<path d="M8 0C3.58 0 0 3.58 0 8c0 3.54 2.29 6.53 5.47 7.59.4.07.55-.17.55-.38 0-.19-.01-.82-.01-1.49-2.01.37-2.53-.49-2.69-.94-.09-.23-.48-.94-.82-1.13-.28-.15-.68-.52-.01-.53.63-.01 1.08.58 1.23.82.72 1.21 1.87.87 2.33.66.07-.52.28-.87.51-1.07-1.78-.2-3.64-.89-3.64-3.95 0-.87.31-1.59.82-2.15-.08-.2-.36-1.02.08-2.12 0 0 .67-.21 2.2.82.64-.18 1.32-.27 2-.27s1.36.09 2 .27c1.53-1.04 2.2-.82 2.2-.82.44 1.1.16 1.92.08 2.12.51.56.82 1.27.82 2.15 0 3.07-1.87 3.75-3.65 3.95.29.25.54.73.54 1.48 0 1.07-.01 1.93-.01 2.2 0 .21.15.46.55.38A8.01 8.01 0 0 0 16 8c0-4.42-3.58-8-8-8z"></path>'
	},
	link: {
		attrs: 'fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"',
		body: '<path d="M6.5 9.5a3.5 3.5 0 0 0 5 0l2-2a3.5 3.5 0 0 0-5-5l-1 1"></path><path d="M9.5 6.5a3.5 3.5 0 0 0-5 0l-2 2a3.5 3.5 0 0 0 5 5l1-1"></path>'
	},
	check: {
		attrs: 'fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"',
		body: '<path d="M3 8.5l3.5 3.5L13 4.5"></path>'
	},
	copy: {
		attrs: 'fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"',
		body: '<rect x="5" y="5" width="9" height="9" rx="1"></rect><path d="M3 11H2.5A1.5 1.5 0 0 1 1 9.5v-7A1.5 1.5 0 0 1 2.5 1h7A1.5 1.5 0 0 1 11 2.5V3"></path>'
	},
	print: {
		attrs: 'fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"',
		body: '<path d="M4 5V2h8v3"></path><rect x="2" y="5" width="12" height="6" rx="1"></rect><path d="M4 11v3h8v-3"></path>'
	}
};

export function iconSvg(name, size = 13) {
	const entry = ICON_REGISTRY[name];
	if (!entry) {
		return "";
	}
	const dim = Number(size) || 13;
	return `<svg width="${dim}" height="${dim}" ${SVG_NS_ATTRS} ${entry.attrs}>${entry.body}</svg>`;
}

export function hydrateIcons(root = document) {
	if (!root) {
		return;
	}
	for (const el of root.querySelectorAll("[data-icon]")) {
		const name = el.dataset.icon;
		const size = Number(el.dataset.iconSize) || 13;
		const markup = iconSvg(name, size);
		if (markup) {
			el.innerHTML = markup;
		}
	}
}
