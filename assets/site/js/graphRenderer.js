const EDGE_VERTEX_SHADER = `#version 300 es
precision highp float;

layout(location = 0) in float aT;
layout(location = 1) in vec2 aP0;
layout(location = 2) in vec2 aC1;
layout(location = 3) in vec2 aC2;
layout(location = 4) in vec2 aP1;
layout(location = 5) in vec4 aColor;

uniform vec2 uResolution;
uniform vec2 uPan;
uniform float uZoom;

out vec4 vColor;

void main() {
	float t = aT;
	float u = 1.0 - t;
	float tt = t * t;
	float uu = u * u;
	vec2 worldPos = (uu * u) * aP0 + (3.0 * uu * t) * aC1 + (3.0 * u * tt) * aC2 + (tt * t) * aP1;
	vec2 screenPos = worldPos * uZoom + uPan;
	vec2 clip = (screenPos / uResolution) * 2.0 - 1.0;
	clip.y = -clip.y;
	gl_Position = vec4(clip, 0.0, 1.0);
	vColor = aColor;
}
`;

const EDGE_FRAGMENT_SHADER = `#version 300 es
precision highp float;

in vec4 vColor;
out vec4 outColor;

void main() {
	outColor = vColor;
}
`;

const ARROW_VERTEX_SHADER = `#version 300 es
precision highp float;

layout(location = 0) in vec2 aTri;
layout(location = 1) in vec2 aTip;
layout(location = 2) in vec2 aDir;
layout(location = 3) in float aSize;
layout(location = 4) in vec4 aColor;

uniform vec2 uResolution;
uniform vec2 uPan;
uniform float uZoom;

out vec4 vColor;

void main() {
	vec2 n = normalize(aDir);
	vec2 perp = vec2(-n.y, n.x);
	float s = aSize / max(uZoom, 0.35);
	vec2 worldPos = aTip + (n * aTri.x + perp * aTri.y) * s;
	vec2 screenPos = worldPos * uZoom + uPan;
	vec2 clip = (screenPos / uResolution) * 2.0 - 1.0;
	clip.y = -clip.y;
	gl_Position = vec4(clip, 0.0, 1.0);
	vColor = aColor;
}
`;

const NODE_VERTEX_SHADER = `#version 300 es
precision highp float;

layout(location = 0) in vec2 aQuad;
layout(location = 1) in vec2 aPos;
layout(location = 2) in float aRadius;
layout(location = 3) in vec4 aFillColor;
layout(location = 4) in vec4 aBorderColor;
layout(location = 5) in float aFlags;

uniform vec2 uResolution;
uniform vec2 uPan;
uniform float uZoom;

out vec2 vLocal;
out float vRadiusPx;
out vec4 vFillColor;
out vec4 vBorderColor;
out float vFlags;

void main() {
	float pad = 1.35;
	vec2 worldPos = aPos + aQuad * (aRadius * pad);
	vec2 screenPos = worldPos * uZoom + uPan;
	vec2 clip = (screenPos / uResolution) * 2.0 - 1.0;
	clip.y = -clip.y;
	gl_Position = vec4(clip, 0.0, 1.0);
	vLocal = aQuad * pad;
	vRadiusPx = aRadius * uZoom;
	vFillColor = aFillColor;
	vBorderColor = aBorderColor;
	vFlags = aFlags;
}
`;

const NODE_FRAGMENT_SHADER = `#version 300 es
precision highp float;

in vec2 vLocal;
in float vRadiusPx;
in vec4 vFillColor;
in vec4 vBorderColor;
in float vFlags;

out vec4 outColor;

void main() {
	float dist = length(vLocal);
	float aa = 1.6 / max(vRadiusPx, 1.0);
	int flags = int(vFlags + 0.5);
	bool isSelected = (flags & 1) != 0;
	bool isHovered = (flags & 2) != 0;
	bool isCycle = (flags & 4) != 0;

	if (isSelected || isHovered) {
		float haloOuter = 1.30;
		float haloInner = 1.12;
		if (dist > haloOuter) {
			discard;
		}
		if (dist > 1.0) {
			float ring = smoothstep(haloInner - aa, haloInner, dist) * (1.0 - smoothstep(haloOuter - aa, haloOuter, dist));
			if (ring <= 0.01) {
				discard;
			}
			outColor = vec4(vBorderColor.rgb, ring * (isSelected ? 0.85 : 0.55));
			return;
		}
	} else if (dist > 1.0) {
		discard;
	}

	float borderWidth = isCycle ? 0.28 : 0.16;
	float borderStart = 1.0 - max(borderWidth, 2.0 / max(vRadiusPx, 1.0));
	float borderMask = smoothstep(borderStart - aa, borderStart + aa, dist);
	vec4 col = mix(vFillColor, vBorderColor, borderMask);
	float alphaMask = 1.0 - smoothstep(1.0 - aa, 1.0, dist);
	outColor = vec4(col.rgb, col.a * alphaMask);
}
`;

function compileShader(gl, type, source) {
	const shader = gl.createShader(type);
	gl.shaderSource(shader, source);
	gl.compileShader(shader);
	if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
		const info = gl.getShaderInfoLog(shader);
		gl.deleteShader(shader);
		throw new Error(info || "Shader compile error");
	}
	return shader;
}

function createProgram(gl, vsSource, fsSource) {
	const vs = compileShader(gl, gl.VERTEX_SHADER, vsSource);
	const fs = compileShader(gl, gl.FRAGMENT_SHADER, fsSource);
	const prog = gl.createProgram();
	gl.attachShader(prog, vs);
	gl.attachShader(prog, fs);
	gl.linkProgram(prog);
	gl.deleteShader(vs);
	gl.deleteShader(fs);
	if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
		const info = gl.getProgramInfoLog(prog);
		gl.deleteProgram(prog);
		throw new Error(info || "Program link error");
	}
	return prog;
}

const HLJS_PALETTES = {
	dark: {
		red: [1.0, 0.482, 0.447],
		lightBlue: [0.647, 0.839, 1.0],
		purple: [0.824, 0.659, 1.0],
		orange: [1.0, 0.651, 0.341],
		blue: [0.475, 0.753, 1.0],
		green: [0.494, 0.906, 0.529],
		gray: [0.545, 0.580, 0.620],
		text: [0.902, 0.929, 0.953]
	},
	light: {
		red: [0.812, 0.133, 0.180],
		lightBlue: [0.039, 0.188, 0.412],
		purple: [0.510, 0.314, 0.875],
		orange: [0.584, 0.220, 0.0],
		blue: [0.020, 0.314, 0.682],
		green: [0.067, 0.388, 0.161],
		gray: [0.341, 0.376, 0.416],
		text: [0.141, 0.161, 0.184]
	}
};

function rgbToCss(rgb, alpha = 1) {
	const r = Math.round(rgb[0] * 255);
	const g = Math.round(rgb[1] * 255);
	const b = Math.round(rgb[2] * 255);
	return alpha < 1 ? `rgba(${r}, ${g}, ${b}, ${alpha})` : `rgb(${r}, ${g}, ${b})`;
}

function hashString(str) {
	let h = 2166136261;
	for (let i = 0; i < str.length; i += 1) {
		h ^= str.charCodeAt(i);
		h = Math.imul(h, 16777619);
	}
	return (h >>> 0) / 4294967296;
}

export const DEFAULT_PHYSICS_CONFIG = {
	repulsionScale: 90.0,
	repulsionMin: 0.001,
	repulsionMax: 200.0,
	springScale: 0.4,
	springMin: 0.001,
	springMax: 50.0,
	damping: 0.5,
	dampingMin: 0.001,
	dampingMax: 0.9999,
	gravityScale: 0.25,
	gravityMin: 0.0,
	gravityMax: 50.0,
	spacingScale: 1.0,
	spacingMin: 0.1,
	spacingMax: 10.0,
	nodeScale: 3.5,
	nodeMin: 0.1,
	nodeMax: 12.0,
	nodeStep: 0.05,
	edgeAlpha: 0.07,
	edgeAlphaMin: 0.005,
	edgeAlphaMax: 1.0,
	edgeAlphaStep: 0.005
};

export function sliderToLogValue(t, minVal, maxVal) {
	const clamped = Math.min(1, Math.max(0, Number(t) || 0));
	return minVal * Math.pow(maxVal / minVal, clamped);
}

export function logValueToSlider(val, minVal, maxVal) {
	const clamped = Math.min(maxVal, Math.max(minVal, Number(val) || minVal));
	return Math.min(1, Math.max(0, Math.log(clamped / minVal) / Math.log(maxVal / minVal)));
}

export function sliderToPowerValue(t, minVal, maxVal, power = 3) {
	const clamped = Math.min(1, Math.max(0, Number(t) || 0));
	return minVal + (maxVal - minVal) * Math.pow(clamped, power);
}

export function powerValueToSlider(val, minVal, maxVal, power = 3) {
	const clamped = Math.min(maxVal, Math.max(minVal, Number(val) || minVal));
	return Math.min(1, Math.max(0, Math.pow((clamped - minVal) / Math.max(1e-9, maxVal - minVal), 1 / power)));
}

export function sliderToDamping(t) {
	const gammaMax = 1.0 - DEFAULT_PHYSICS_CONFIG.dampingMin;
	const gammaMin = 1.0 - DEFAULT_PHYSICS_CONFIG.dampingMax;
	const clamped = Math.min(1, Math.max(0, Number(t) || 0));
	const gamma = gammaMax * Math.pow(gammaMin / gammaMax, clamped);
	return Math.min(DEFAULT_PHYSICS_CONFIG.dampingMax, Math.max(DEFAULT_PHYSICS_CONFIG.dampingMin, 1.0 - gamma));
}

export function dampingToSlider(damping) {
	const gammaMax = 1.0 - DEFAULT_PHYSICS_CONFIG.dampingMin;
	const gammaMin = 1.0 - DEFAULT_PHYSICS_CONFIG.dampingMax;
	const clamped = Math.min(DEFAULT_PHYSICS_CONFIG.dampingMax, Math.max(DEFAULT_PHYSICS_CONFIG.dampingMin, Number(damping) || DEFAULT_PHYSICS_CONFIG.damping));
	const gamma = 1.0 - clamped;
	return Math.min(1, Math.max(0, Math.log(gamma / gammaMax) / Math.log(gammaMin / gammaMax)));
}

export class DependencyGraphRenderer {
	constructor(glCanvas, labelCanvas, callbacks = {}) {
		this.glCanvas = glCanvas;
		this.labelCanvas = labelCanvas;
		this.labelCtx = labelCanvas.getContext("2d");
		this.onSelectNode = callbacks.onSelectNode || null;
		this.onHoverNode = callbacks.onHoverNode || null;
		this.onZoomChange = callbacks.onZoomChange || null;

		this.nodes = [];
		this.edges = [];
		this.clusters = [];
		this.nodeByPath = new Map();
		this.selectedPath = null;
		this.hoveredPath = null;
		this.layoutMode = "force";
		this.dragNodesEnabled = false;
		this.draggedNode = null;
		this.isDark = true;

		this.styleOptions = {
			spacingScale: DEFAULT_PHYSICS_CONFIG.spacingScale,
			nodeScale: DEFAULT_PHYSICS_CONFIG.nodeScale,
			edgeAlpha: DEFAULT_PHYSICS_CONFIG.edgeAlpha,
			showLabels: true,
			showClusters: true,
			showArrows: true,
			focusEdgesOnly: false,
			nodeColorMode: "depth",
			edgeColorMode: "source"
		};

		this.livePhysicsEnabled = true;
		this.physicsOptions = {
			repulsionScale: DEFAULT_PHYSICS_CONFIG.repulsionScale,
			springScale: DEFAULT_PHYSICS_CONFIG.springScale,
			damping: DEFAULT_PHYSICS_CONFIG.damping,
			gravityScale: DEFAULT_PHYSICS_CONFIG.gravityScale
		};
		this.physicsRafId = 0;
		this.physicsRunning = false;
		this.nodeDataBuffer = null;
		this.edgeDataBuffer = null;
		this.arrowDataBuffer = null;
		this.edgeIndexPairs = [];

		this.panX = 0;
		this.panY = 0;
		this.zoom = 1;
		this.isDragging = false;
		this.dragMoved = false;
		this.lastMouseX = 0;
		this.lastMouseY = 0;
		this.activePointers = new Map();
		this.pinchDistance = 0;
		this.pinchCenterX = 0;
		this.pinchCenterY = 0;

		this.gl = glCanvas.getContext("webgl2", { antialias: true, alpha: false });
		this.glReady = false;
		if (this.gl) {
			this.initWebGL();
		}

		this.bindEvents();
		this.resize();
	}

	setTheme(isDark) {
		this.isDark = Boolean(isDark);
		this.uploadBuffers();
		this.render();
	}

	setStyleOptions(partial, relayout = false) {
		Object.assign(this.styleOptions, partial);
		if (relayout) {
			this.applyLayout();
		} else {
			this.uploadBuffers();
		}
		this.render();
	}

	setDragNodesEnabled(enabled) {
		this.dragNodesEnabled = Boolean(enabled);
		if (!this.dragNodesEnabled) {
			this.draggedNode = null;
		}
	}

	setLivePhysicsEnabled(enabled) {
		this.livePhysicsEnabled = Boolean(enabled);
		if (!this.livePhysicsEnabled) {
			this.stopPhysicsLoop();
		} else if (this.nodes.length > 0) {
			this.wakePhysics();
		}
	}

	setPhysicsOptions(partial) {
		Object.assign(this.physicsOptions, partial);
		if (this.livePhysicsEnabled && this.nodes.length > 0) {
			this.wakePhysics();
		}
	}

	stopPhysicsLoop() {
		this.physicsRunning = false;
		if (this.physicsRafId) {
			cancelAnimationFrame(this.physicsRafId);
			this.physicsRafId = 0;
		}
	}

	wakePhysics() {
		if (!this.livePhysicsEnabled || this.nodes.length === 0) {
			return;
		}
		if (this.physicsRunning) {
			return;
		}
		this.physicsRunning = true;
		const tick = () => {
			if (!this.physicsRunning || !this.livePhysicsEnabled) {
				this.physicsRafId = 0;
				return;
			}
			const energy = this.stepPhysics();
			if (energy < 0.015 && !this.draggedNode) {
				this.physicsRunning = false;
				this.physicsRafId = 0;
				return;
			}
			this.physicsRafId = requestAnimationFrame(tick);
		};
		this.physicsRafId = requestAnimationFrame(tick);
	}

	relaunchPhysics() {
		if (this.nodes.length === 0) {
			return;
		}
		if (this.layoutMode === "force") {
			for (let i = 0; i < this.nodes.length; i += 1) {
				const n = this.nodes[i];
				const h1 = hashString(`${n.path}:relaunchA`);
				const h2 = hashString(`${n.path}:relaunchB`);
				const angle = (h1 * 2 - 1) * Math.PI;
				const impulse = (18 + h2 * 36) * this.styleOptions.spacingScale;
				n.vx = Math.cos(angle) * impulse;
				n.vy = Math.sin(angle) * impulse;
			}
			if (this.livePhysicsEnabled) {
				this.wakePhysics();
			} else {
				this.applyLayout();
				this.fitToScreen();
			}
		} else {
			for (let i = 0; i < this.nodes.length; i += 1) {
				const n = this.nodes[i];
				const h1 = hashString(`${n.path}:relaunchA`);
				const angle = (h1 * 2 - 1) * Math.PI;
				n.vx = Math.cos(angle) * 20;
				n.vy = Math.sin(angle) * 20;
			}
			if (this.livePhysicsEnabled) {
				this.wakePhysics();
			} else {
				this.applyLayout();
			}
		}
	}

	stepPhysics() {
		const count = this.nodes.length;
		if (count === 0) {
			return 0;
		}
		const s = this.styleOptions.spacingScale;
		const kRepel = 11500.0 * s * s * this.physicsOptions.repulsionScale;
		const kSpringSame = 0.045 * this.physicsOptions.springScale;
		const kSpringCross = 0.014 * this.physicsOptions.springScale;
		const restLen = 135.0 * s;
		const kGravity = 0.028 * this.physicsOptions.gravityScale;
		const damping = Math.min(0.96, Math.max(0.4, this.physicsOptions.damping));
		const cutoffDist = Math.sqrt(480000.0) * s;
		const cutoffSq = cutoffDist * cutoffDist;
		const invCell = 1.0 / cutoffDist;

		const grid = new Map();
		for (let i = 0; i < count; i += 1) {
			const ni = this.nodes[i];
			const ax = ni.anchorX !== undefined ? ni.anchorX : 0;
			const ay = ni.anchorY !== undefined ? ni.anchorY : 0;
			ni.vx += (ax - ni.x) * kGravity;
			ni.vy += (ay - ni.y) * kGravity;

			const cx = Math.floor(ni.x * invCell);
			const cy = Math.floor(ni.y * invCell);
			const key = (cx + 32768) * 65536 + (cy + 32768);
			let bucket = grid.get(key);
			if (!bucket) {
				bucket = [];
				grid.set(key, bucket);
			}
			bucket.push(i);
		}

		for (let i = 0; i < count; i += 1) {
			const ni = this.nodes[i];
			const cx = Math.floor(ni.x * invCell);
			const cy = Math.floor(ni.y * invCell);

			for (let ox = -1; ox <= 1; ox += 1) {
				for (let oy = -1; oy <= 1; oy += 1) {
					const bucket = grid.get((cx + ox + 32768) * 65536 + (cy + oy + 32768));
					if (!bucket) {
						continue;
					}
					for (let b = 0; b < bucket.length; b += 1) {
						const j = bucket[b];
						if (j <= i) {
							continue;
						}
						const nj = this.nodes[j];
						let dx = ni.x - nj.x;
						let dy = ni.y - nj.y;
						let d2 = dx * dx + dy * dy;
						if (d2 < 1.0) {
							dx = 1.0;
							dy = 0.5;
							d2 = 1.25;
						}
						if (d2 > cutoffSq) {
							continue;
						}
						const dist = Math.sqrt(d2);
						const sameCluster = ni.clusterKey === nj.clusterKey;
						const minDist = (ni.radius + nj.radius + (sameCluster ? 44.0 : 72.0)) * s;
						let force = (kRepel / d2) * (sameCluster ? 0.85 : 1.25);
						if (dist < minDist) {
							force += (minDist - dist) * 0.65;
						}
						const fx = (dx / dist) * force;
						const fy = (dy / dist) * force;
						ni.vx += fx;
						ni.vy += fy;
						nj.vx -= fx;
						nj.vy -= fy;
					}
				}
			}
		}

		for (let i = 0; i < this.edgeIndexPairs.length; i += 2) {
			const ia = this.edgeIndexPairs[i];
			const ib = this.edgeIndexPairs[i + 1];
			const a = this.nodes[ia];
			const b = this.nodes[ib];
			const dx = b.x - a.x;
			const dy = b.y - a.y;
			const dist = Math.max(1.0, Math.hypot(dx, dy));
			const k = a.clusterKey === b.clusterKey ? kSpringSame : kSpringCross;
			const f = (dist - restLen) * k;
			const fx = (dx / dist) * f;
			const fy = (dy / dist) * f;
			a.vx += fx;
			a.vy += fy;
			b.vx -= fx;
			b.vy -= fy;
		}

		let totalEnergy = 0;
		const maxMove = 45.0 * s;
		for (let i = 0; i < count; i += 1) {
			const n = this.nodes[i];
			if (n === this.draggedNode) {
				n.vx = 0;
				n.vy = 0;
				continue;
			}
			n.vx *= damping;
			n.vy *= damping;
			const speed = Math.hypot(n.vx, n.vy);
			if (speed > maxMove) {
				n.vx = (n.vx / speed) * maxMove;
				n.vy = (n.vy / speed) * maxMove;
			}
			n.x += n.vx;
			n.y += n.vy;
			totalEnergy += n.vx * n.vx + n.vy * n.vy;
		}

		this.uploadBuffers();
		this.render();
		return totalEnergy / count;
	}

	initWebGL() {
		const gl = this.gl;

		this.edgeProg = createProgram(gl, EDGE_VERTEX_SHADER, EDGE_FRAGMENT_SHADER);
		this.arrowProg = createProgram(gl, ARROW_VERTEX_SHADER, EDGE_FRAGMENT_SHADER);
		this.nodeProg = createProgram(gl, NODE_VERTEX_SHADER, NODE_FRAGMENT_SHADER);

		this.edgeUniforms = {
			uResolution: gl.getUniformLocation(this.edgeProg, "uResolution"),
			uPan: gl.getUniformLocation(this.edgeProg, "uPan"),
			uZoom: gl.getUniformLocation(this.edgeProg, "uZoom")
		};
		this.arrowUniforms = {
			uResolution: gl.getUniformLocation(this.arrowProg, "uResolution"),
			uPan: gl.getUniformLocation(this.arrowProg, "uPan"),
			uZoom: gl.getUniformLocation(this.arrowProg, "uZoom")
		};
		this.nodeUniforms = {
			uResolution: gl.getUniformLocation(this.nodeProg, "uResolution"),
			uPan: gl.getUniformLocation(this.nodeProg, "uPan"),
			uZoom: gl.getUniformLocation(this.nodeProg, "uZoom")
		};

		const quadVerts = new Float32Array([
			-1, -1, 1, -1, -1, 1,
			-1, 1, 1, -1, 1, 1
		]);

		this.edgeSegments = 16;
		const tArr = new Float32Array(this.edgeSegments + 1);
		for (let i = 0; i <= this.edgeSegments; i += 1) {
			tArr[i] = i / this.edgeSegments;
		}
		this.edgeVao = gl.createVertexArray();
		gl.bindVertexArray(this.edgeVao);
		this.edgeTBuf = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, this.edgeTBuf);
		gl.bufferData(gl.ARRAY_BUFFER, tArr, gl.STATIC_DRAW);
		gl.enableVertexAttribArray(0);
		gl.vertexAttribPointer(0, 1, gl.FLOAT, false, 0, 0);

		this.edgeInstanceBuf = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, this.edgeInstanceBuf);
		const edgeStride = 12 * 4;
		for (let loc = 1; loc <= 4; loc += 1) {
			gl.enableVertexAttribArray(loc);
			gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, edgeStride, (loc - 1) * 8);
			gl.vertexAttribDivisor(loc, 1);
		}
		gl.enableVertexAttribArray(5);
		gl.vertexAttribPointer(5, 4, gl.FLOAT, false, edgeStride, 32);
		gl.vertexAttribDivisor(5, 1);

		const triVerts = new Float32Array([
			0.0, 0.0,
			-1.0, 0.42,
			-1.0, -0.42
		]);
		this.arrowVao = gl.createVertexArray();
		gl.bindVertexArray(this.arrowVao);
		this.arrowTriBuf = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, this.arrowTriBuf);
		gl.bufferData(gl.ARRAY_BUFFER, triVerts, gl.STATIC_DRAW);
		gl.enableVertexAttribArray(0);
		gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

		this.arrowInstanceBuf = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, this.arrowInstanceBuf);
		const arrowStride = 9 * 4;
		gl.enableVertexAttribArray(1);
		gl.vertexAttribPointer(1, 2, gl.FLOAT, false, arrowStride, 0);
		gl.vertexAttribDivisor(1, 1);
		gl.enableVertexAttribArray(2);
		gl.vertexAttribPointer(2, 2, gl.FLOAT, false, arrowStride, 8);
		gl.vertexAttribDivisor(2, 1);
		gl.enableVertexAttribArray(3);
		gl.vertexAttribPointer(3, 1, gl.FLOAT, false, arrowStride, 16);
		gl.vertexAttribDivisor(3, 1);
		gl.enableVertexAttribArray(4);
		gl.vertexAttribPointer(4, 4, gl.FLOAT, false, arrowStride, 20);
		gl.vertexAttribDivisor(4, 1);

		this.nodeVao = gl.createVertexArray();
		gl.bindVertexArray(this.nodeVao);
		this.nodeQuadBuf = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, this.nodeQuadBuf);
		gl.bufferData(gl.ARRAY_BUFFER, quadVerts, gl.STATIC_DRAW);
		gl.enableVertexAttribArray(0);
		gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

		this.nodeInstanceBuf = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, this.nodeInstanceBuf);
		const nodeStride = 12 * 4;
		gl.enableVertexAttribArray(1);
		gl.vertexAttribPointer(1, 2, gl.FLOAT, false, nodeStride, 0);
		gl.vertexAttribDivisor(1, 1);
		gl.enableVertexAttribArray(2);
		gl.vertexAttribPointer(2, 1, gl.FLOAT, false, nodeStride, 8);
		gl.vertexAttribDivisor(2, 1);
		gl.enableVertexAttribArray(3);
		gl.vertexAttribPointer(3, 4, gl.FLOAT, false, nodeStride, 12);
		gl.vertexAttribDivisor(3, 1);
		gl.enableVertexAttribArray(4);
		gl.vertexAttribPointer(4, 4, gl.FLOAT, false, nodeStride, 28);
		gl.vertexAttribDivisor(4, 1);
		gl.enableVertexAttribArray(5);
		gl.vertexAttribPointer(5, 1, gl.FLOAT, false, nodeStride, 44);
		gl.vertexAttribDivisor(5, 1);

		gl.bindVertexArray(null);
		gl.enable(gl.BLEND);
		gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
		this.glReady = true;
	}

	bindEvents() {
		const stage = this.glCanvas.parentElement;

		this.glCanvas.addEventListener("mousedown", (e) => {
			const rect = this.glCanvas.getBoundingClientRect();
			const sx = e.clientX - rect.left;
			const sy = e.clientY - rect.top;
			this.isDragging = true;
			this.dragMoved = false;
			this.lastMouseX = e.clientX;
			this.lastMouseY = e.clientY;
			this.draggedNode = this.dragNodesEnabled ? this.pickNodeAt(sx, sy) : null;
			stage.classList.add("is-dragging");
		});

		window.addEventListener("mousemove", (e) => {
			const rect = this.glCanvas.getBoundingClientRect();
			const sx = e.clientX - rect.left;
			const sy = e.clientY - rect.top;

			if (this.isDragging) {
				const dx = e.clientX - this.lastMouseX;
				const dy = e.clientY - this.lastMouseY;
				if (Math.abs(dx) > 2 || Math.abs(dy) > 2) {
					this.dragMoved = true;
				}
				if (this.draggedNode) {
					this.draggedNode.x += dx / this.zoom;
					this.draggedNode.y += dy / this.zoom;
					this.draggedNode.vx = 0;
					this.draggedNode.vy = 0;
					if (this.livePhysicsEnabled) {
						this.wakePhysics();
					}
					this.uploadBuffers();
				} else {
					this.panX += dx;
					this.panY += dy;
				}
				this.lastMouseX = e.clientX;
				this.lastMouseY = e.clientY;
				this.render();
				return;
			}

			if (sx >= 0 && sx <= this.width && sy >= 0 && sy <= this.height) {
				const hit = this.pickNodeAt(sx, sy);
				const hitPath = hit ? hit.path : null;
				if (hitPath !== this.hoveredPath) {
					this.hoveredPath = hitPath;
					this.uploadBuffers();
					this.render();
				}
				if (this.onHoverNode) {
					this.onHoverNode(hitPath, sx, sy);
				}
			}
		});

		window.addEventListener("mouseup", (e) => {
			if (!this.isDragging) {
				return;
			}
			this.isDragging = false;
			this.draggedNode = null;
			stage.classList.remove("is-dragging");
			if (!this.dragMoved) {
				const rect = this.glCanvas.getBoundingClientRect();
				const hit = this.pickNodeAt(e.clientX - rect.left, e.clientY - rect.top);
				const path = hit ? hit.path : null;
				this.setSelectedNode(path);
				if (this.onSelectNode) {
					this.onSelectNode(path);
				}
			}
		});

		this.glCanvas.addEventListener("mouseleave", () => {
			if (this.hoveredPath) {
				this.hoveredPath = null;
				this.uploadBuffers();
				this.render();
			}
			if (this.onHoverNode) {
				this.onHoverNode(null, 0, 0);
			}
		});

		this.glCanvas.addEventListener("wheel", (e) => {
			e.preventDefault();
			const rect = this.glCanvas.getBoundingClientRect();
			const mx = e.clientX - rect.left;
			const my = e.clientY - rect.top;
			const factor = e.deltaY < 0 ? 1.14 : 0.88;
			this.zoomAt(mx, my, this.zoom * factor);
		}, { passive: false });

		this.glCanvas.addEventListener("touchstart", (e) => {
			if (e.touches.length === 1) {
				const rect = this.glCanvas.getBoundingClientRect();
				const sx = e.touches[0].clientX - rect.left;
				const sy = e.touches[0].clientY - rect.top;
				this.isDragging = true;
				this.dragMoved = false;
				this.lastMouseX = e.touches[0].clientX;
				this.lastMouseY = e.touches[0].clientY;
				this.draggedNode = this.dragNodesEnabled ? this.pickNodeAt(sx, sy) : null;
			} else if (e.touches.length === 2) {
				const rect = this.glCanvas.getBoundingClientRect();
				this.isDragging = false;
				this.draggedNode = null;
				this.pinchDistance = Math.hypot(
					e.touches[0].clientX - e.touches[1].clientX,
					e.touches[0].clientY - e.touches[1].clientY
				);
				this.pinchCenterX = (e.touches[0].clientX + e.touches[1].clientX) * 0.5 - rect.left;
				this.pinchCenterY = (e.touches[0].clientY + e.touches[1].clientY) * 0.5 - rect.top;
			}
		}, { passive: true });

		this.glCanvas.addEventListener("touchmove", (e) => {
			e.preventDefault();
			if (e.touches.length === 1 && this.isDragging) {
				const dx = e.touches[0].clientX - this.lastMouseX;
				const dy = e.touches[0].clientY - this.lastMouseY;
				if (Math.abs(dx) > 3 || Math.abs(dy) > 3) {
					this.dragMoved = true;
				}
				if (this.draggedNode) {
					this.draggedNode.x += dx / this.zoom;
					this.draggedNode.y += dy / this.zoom;
					this.draggedNode.vx = 0;
					this.draggedNode.vy = 0;
					if (this.livePhysicsEnabled) {
						this.wakePhysics();
					}
					this.uploadBuffers();
				} else {
					this.panX += dx;
					this.panY += dy;
				}
				this.lastMouseX = e.touches[0].clientX;
				this.lastMouseY = e.touches[0].clientY;
				this.render();
			} else if (e.touches.length === 2) {
				const rect = this.glCanvas.getBoundingClientRect();
				const cx = (e.touches[0].clientX + e.touches[1].clientX) * 0.5 - rect.left;
				const cy = (e.touches[0].clientY + e.touches[1].clientY) * 0.5 - rect.top;
				const dist = Math.hypot(
					e.touches[0].clientX - e.touches[1].clientX,
					e.touches[0].clientY - e.touches[1].clientY
				);
				this.panX += cx - this.pinchCenterX;
				this.panY += cy - this.pinchCenterY;
				if (this.pinchDistance > 0 && dist > 0) {
					this.zoomAt(cx, cy, this.zoom * (dist / this.pinchDistance));
				} else {
					this.render();
				}
				this.pinchDistance = dist;
				this.pinchCenterX = cx;
				this.pinchCenterY = cy;
			}
		}, { passive: false });

		this.glCanvas.addEventListener("touchend", (e) => {
			if (e.touches.length === 0 && this.isDragging && !this.dragMoved && e.changedTouches.length > 0) {
				const rect = this.glCanvas.getBoundingClientRect();
				const hit = this.pickNodeAt(e.changedTouches[0].clientX - rect.left, e.changedTouches[0].clientY - rect.top);
				const path = hit ? hit.path : null;
				this.setSelectedNode(path);
				if (this.onSelectNode) {
					this.onSelectNode(path);
				}
			}
			if (e.touches.length === 1) {
				const rect = this.glCanvas.getBoundingClientRect();
				this.isDragging = true;
				this.dragMoved = true;
				this.lastMouseX = e.touches[0].clientX;
				this.lastMouseY = e.touches[0].clientY;
				this.draggedNode = this.dragNodesEnabled ? this.pickNodeAt(e.touches[0].clientX - rect.left, e.touches[0].clientY - rect.top) : null;
			} else {
				this.isDragging = false;
				this.draggedNode = null;
			}
			this.pinchDistance = 0;
		}, { passive: true });

		this.glCanvas.addEventListener("touchcancel", () => {
			this.isDragging = false;
			this.draggedNode = null;
			this.pinchDistance = 0;
		}, { passive: true });

		window.addEventListener("resize", () => {
			this.resize();
		});
	}

	zoomAt(screenX, screenY, targetZoom) {
		const nextZoom = Math.min(6.0, Math.max(0.06, targetZoom));
		const worldX = (screenX - this.panX) / this.zoom;
		const worldY = (screenY - this.panY) / this.zoom;
		this.zoom = nextZoom;
		this.panX = screenX - worldX * this.zoom;
		this.panY = screenY - worldY * this.zoom;
		if (this.onZoomChange) {
			this.onZoomChange(this.zoom);
		}
		this.render();
	}

	zoomByFactor(factor) {
		this.zoomAt(this.width / 2, this.height / 2, this.zoom * factor);
	}

	focusNode(path) {
		const n = this.nodeByPath.get(path);
		if (!n) {
			return;
		}
		if (this.zoom < 0.75) {
			this.zoom = 0.9;
		}
		this.panX = this.width / 2 - n.x * this.zoom;
		this.panY = this.height / 2 - n.y * this.zoom;
		if (this.onZoomChange) {
			this.onZoomChange(this.zoom);
		}
		this.render();
	}

	resize() {
		const rect = this.glCanvas.parentElement.getBoundingClientRect();
		const dpr = window.devicePixelRatio || 1;
		const w = Math.max(1, Math.floor(rect.width));
		const h = Math.max(1, Math.floor(rect.height));
		const wasUninitialized = !this.width || this.width <= 1 || !this.height || this.height <= 1;

		this.width = w;
		this.height = h;
		this.dpr = dpr;

		this.glCanvas.width = Math.floor(w * dpr);
		this.glCanvas.height = Math.floor(h * dpr);
		this.labelCanvas.width = Math.floor(w * dpr);
		this.labelCanvas.height = Math.floor(h * dpr);

		if (this.glReady) {
			this.gl.viewport(0, 0, this.glCanvas.width, this.glCanvas.height);
		}
		if (wasUninitialized && w > 1 && h > 1 && this.nodes.length > 0) {
			this.fitToScreen();
		} else {
			this.render();
		}
	}

	setData(filesMap, visiblePathsSet) {
		this.nodes = [];
		this.edges = [];
		this.nodeByPath.clear();

		const paths = Array.from(visiblePathsSet || Object.keys(filesMap)).sort();
		for (const p of paths) {
			const f = filesMap[p];
			if (!f) {
				continue;
			}
			const topDir = p.includes("/") ? p.split("/")[0] : ".";
			const deg = (f.dependentCount || 0) + (f.dependencyCount || 0);
			const node = {
				path: p,
				name: f.name,
				topDir,
				clusterKey: this.getClusterKey(p),
				language: f.language || "Other",
				category: f.category || "other",
				depth: Number(f.dependencyDepth || 0),
				dependencyCount: f.dependencyCount || 0,
				dependentCount: f.dependentCount || 0,
				dependencies: f.dependencies || [],
				includedBy: f.includedBy || [],
				isRoot: Boolean(f.isRoot),
				isLeaf: Boolean(f.isLeaf),
				inCycle: Boolean(f.inCycle),
				radius: Math.min(18, Math.max(6, 5.5 + Math.sqrt(deg) * 1.4)),
				x: 0,
				y: 0,
				vx: 0,
				vy: 0,
				anchorX: 0,
				anchorY: 0
			};
			this.nodes.push(node);
			this.nodeByPath.set(p, node);
		}

		const idxByPath = new Map();
		for (let i = 0; i < this.nodes.length; i += 1) {
			idxByPath.set(this.nodes[i].path, i);
		}
		this.edgeIndexPairs = [];
		for (const node of this.nodes) {
			const fromIdx = idxByPath.get(node.path);
			for (const dep of node.dependencies) {
				if (this.nodeByPath.has(dep) && dep !== node.path) {
					this.edges.push({
						from: node.path,
						to: dep
					});
					this.edgeIndexPairs.push(fromIdx, idxByPath.get(dep));
				}
			}
		}

		this.applyLayout();
		this.fitToScreen();
	}

	setLayoutMode(mode) {
		this.layoutMode = mode;
		this.applyLayout();
		this.fitToScreen();
	}

	applyLayout() {
		this.clusters = [];
		if (this.nodes.length === 0) {
			this.uploadBuffers();
			return;
		}

		this.stopPhysicsLoop();
		if (this.layoutMode === "clustered") {
			this.computeClusteredGridLayout();
		} else if (this.layoutMode === "force") {
			this.computeClusteredForceLayout();
		} else if (this.layoutMode === "radial") {
			this.computeRadialLayout();
		} else {
			this.computeHierarchyLayout();
		}

		for (let i = 0; i < this.nodes.length; i += 1) {
			const n = this.nodes[i];
			if (this.layoutMode !== "force") {
				n.anchorX = n.x;
				n.anchorY = n.y;
			}
			n.vx = 0;
			n.vy = 0;
		}
		this.uploadBuffers();
	}

	getClusterKey(path) {
		const parts = path.split("/");
		if (parts.length <= 1) {
			return "root";
		}
		if (parts.length >= 3 && (parts[0] === "include" || parts[0] === "src" || parts[0] === "docs")) {
			return `${parts[0]}/${parts[1]}`;
		}
		return parts[0];
	}

	computeClusteredGridLayout() {
		const s = this.styleOptions.spacingScale;
		const cellW = 140 * s;
		const cellH = 62 * s;
		const clusterPad = 56 * s;
		const clusterGap = 90 * s;

		const clusterMap = new Map();
		for (const n of this.nodes) {
			const key = this.getClusterKey(n.path);
			if (!clusterMap.has(key)) {
				clusterMap.set(key, []);
			}
			clusterMap.get(key).push(n);
		}

		const keys = Array.from(clusterMap.keys()).sort((a, b) => clusterMap.get(b).length - clusterMap.get(a).length);
		const boxes = [];
		for (const key of keys) {
			const list = clusterMap.get(key);
			list.sort((a, b) => (b.dependentCount + b.dependencyCount) - (a.dependentCount + a.dependencyCount) || a.name.localeCompare(b.name));
			const cols = Math.max(1, Math.ceil(Math.sqrt(list.length * 1.15)));
			const rows = Math.max(1, Math.ceil(list.length / cols));
			const w = cols * cellW + clusterPad * 2;
			const h = rows * cellH + clusterPad * 2;
			boxes.push({ key, list, cols, rows, w, h, x: 0, y: 0 });
		}

		const totalArea = boxes.reduce((acc, b) => acc + (b.w + clusterGap) * (b.h + clusterGap), 0);
		const targetRowWidth = Math.max(1400 * s, Math.sqrt(totalArea) * 1.35);

		let cursorX = 0;
		let cursorY = 0;
		let rowHeight = 0;
		for (const b of boxes) {
			if (cursorX > 0 && cursorX + b.w > targetRowWidth) {
				cursorX = 0;
				cursorY += rowHeight + clusterGap;
				rowHeight = 0;
			}
			b.x = cursorX;
			b.y = cursorY;
			cursorX += b.w + clusterGap;
			if (b.h > rowHeight) {
				rowHeight = b.h;
			}
		}

		for (const b of boxes) {
			for (let i = 0; i < b.list.length; i += 1) {
				const col = i % b.cols;
				const row = Math.floor(i / b.cols);
				const n = b.list[i];
				n.x = b.x + clusterPad + (col + 0.5) * cellW;
				n.y = b.y + clusterPad + (row + 0.5) * cellH;
			}
			this.clusters.push({
				name: b.key,
				x: b.x,
				y: b.y,
				w: b.w,
				h: b.h,
				count: b.list.length
			});
		}
	}

	computeClusteredForceLayout() {
		const s = this.styleOptions.spacingScale;
		const clusterGroups = new Map();
		for (const n of this.nodes) {
			const key = this.getClusterKey(n.path);
			if (!clusterGroups.has(key)) {
				clusterGroups.set(key, []);
			}
			clusterGroups.get(key).push(n);
		}
		const clusters = Array.from(clusterGroups.keys()).sort((a, b) => clusterGroups.get(b).length - clusterGroups.get(a).length);
		const clusterCount = Math.max(1, clusters.length);
		const clusterRadius = Math.max(420, Math.sqrt(this.nodes.length) * 105) * s;
		const anchors = new Map();
		for (let i = 0; i < clusters.length; i += 1) {
			const angle = (i / clusterCount) * Math.PI * 2;
			const ringScale = clusterCount > 6 ? (0.85 + 0.3 * (i % 2)) : 1.0;
			anchors.set(clusters[i], {
				x: Math.cos(angle) * clusterRadius * ringScale,
				y: Math.sin(angle) * clusterRadius * ringScale
			});
		}

		for (const n of this.nodes) {
			const key = this.getClusterKey(n.path);
			const anchor = anchors.get(key);
			const h1 = hashString(n.path);
			const h2 = hashString(`${n.path}:y`);
			const angle = h1 * Math.PI * 2;
			const spread = Math.max(90, Math.sqrt(clusterGroups.get(key).length) * 44) * s;
			const r = (24 + h2 * spread);
			n.x = anchor.x + Math.cos(angle) * r;
			n.y = anchor.y + Math.sin(angle) * r;
		}

		const count = this.nodes.length;
		const vx = new Float64Array(count);
		const vy = new Float64Array(count);
		const nodeCluster = new Array(count);
		const idxMap = new Map();
		for (let i = 0; i < count; i += 1) {
			idxMap.set(this.nodes[i].path, i);
			nodeCluster[i] = this.getClusterKey(this.nodes[i].path);
		}

		for (let i = 0; i < count; i += 1) {
			const anchor = anchors.get(nodeCluster[i]);
			this.nodes[i].anchorX = anchor.x;
			this.nodes[i].anchorY = anchor.y;
		}

		const iterations = count > 350 ? 110 : 170;
		const kRepel = 11500.0 * s * s * this.physicsOptions.repulsionScale;
		const kSpringSame = 0.045 * this.physicsOptions.springScale;
		const kSpringCross = 0.014 * this.physicsOptions.springScale;
		const restLen = 135.0 * s;
		const kGravity = 0.032 * this.physicsOptions.gravityScale;
		const damping = Math.min(0.96, Math.max(0.4, this.physicsOptions.damping));
		const cutoffDist = Math.sqrt(480000.0) * s;
		const cutoffSq = cutoffDist * cutoffDist;
		const invCell = 1.0 / cutoffDist;

		for (let iter = 0; iter < iterations; iter += 1) {
			const stepScale = 1.0 - iter / (iterations * 1.08);
			const grid = new Map();

			for (let i = 0; i < count; i += 1) {
				const ni = this.nodes[i];
				const anchor = anchors.get(nodeCluster[i]);
				vx[i] += (anchor.x - ni.x) * kGravity;
				vy[i] += (anchor.y - ni.y) * kGravity;

				const cx = Math.floor(ni.x * invCell);
				const cy = Math.floor(ni.y * invCell);
				const key = (cx + 32768) * 65536 + (cy + 32768);
				let bucket = grid.get(key);
				if (!bucket) {
					bucket = [];
					grid.set(key, bucket);
				}
				bucket.push(i);
			}

			for (let i = 0; i < count; i += 1) {
				const ni = this.nodes[i];
				const cx = Math.floor(ni.x * invCell);
				const cy = Math.floor(ni.y * invCell);

				for (let ox = -1; ox <= 1; ox += 1) {
					for (let oy = -1; oy <= 1; oy += 1) {
						const bucket = grid.get((cx + ox + 32768) * 65536 + (cy + oy + 32768));
						if (!bucket) {
							continue;
						}
						for (let b = 0; b < bucket.length; b += 1) {
							const j = bucket[b];
							if (j <= i) {
								continue;
							}
							const nj = this.nodes[j];
							let dx = ni.x - nj.x;
							let dy = ni.y - nj.y;
							let d2 = dx * dx + dy * dy;
							if (d2 < 1.0) {
								dx = 1.0;
								dy = 0.5;
								d2 = 1.25;
							}
							if (d2 > cutoffSq) {
								continue;
							}
							const dist = Math.sqrt(d2);
							const sameCluster = nodeCluster[i] === nodeCluster[j];
							const minDist = (ni.radius + nj.radius + (sameCluster ? 44.0 : 72.0)) * s;
							let force = (kRepel / d2) * (sameCluster ? 0.85 : 1.25);
							if (dist < minDist) {
								force += (minDist - dist) * 0.65;
							}
							const fx = (dx / dist) * force;
							const fy = (dy / dist) * force;
							vx[i] += fx;
							vy[i] += fy;
							vx[j] -= fx;
							vy[j] -= fy;
						}
					}
				}
			}

			for (const e of this.edges) {
				const ia = idxMap.get(e.from);
				const ib = idxMap.get(e.to);
				if (ia === undefined || ib === undefined) {
					continue;
				}
				const a = this.nodes[ia];
				const b = this.nodes[ib];
				const dx = b.x - a.x;
				const dy = b.y - a.y;
				const dist = Math.max(1.0, Math.hypot(dx, dy));
				const k = nodeCluster[ia] === nodeCluster[ib] ? kSpringSame : kSpringCross;
				const f = (dist - restLen) * k;
				const fx = (dx / dist) * f;
				const fy = (dy / dist) * f;
				vx[ia] += fx;
				vy[ia] += fy;
				vx[ib] -= fx;
				vy[ib] -= fy;
			}

			for (let i = 0; i < count; i += 1) {
				vx[i] *= damping;
				vy[i] *= damping;
				const speed = Math.hypot(vx[i], vy[i]);
				const maxMove = 60.0 * stepScale * s;
				if (speed > maxMove) {
					vx[i] = (vx[i] / speed) * maxMove;
					vy[i] = (vy[i] / speed) * maxMove;
				}
				this.nodes[i].x += vx[i];
				this.nodes[i].y += vy[i];
			}
		}

		for (let pass = 0; pass < 8; pass += 1) {
			for (let i = 0; i < count; i += 1) {
				const ni = this.nodes[i];
				for (let j = i + 1; j < count; j += 1) {
					const nj = this.nodes[j];
					const dx = ni.x - nj.x;
					const dy = ni.y - nj.y;
					const dist = Math.hypot(dx, dy);
					const minDist = (ni.radius + nj.radius + 26.0) * s;
					if (dist > 0.001 && dist < minDist) {
						const push = (minDist - dist) * 0.5;
						const px = (dx / dist) * push;
						const py = (dy / dist) * push;
						ni.x += px;
						ni.y += py;
						nj.x -= px;
						nj.y -= py;
					}
				}
			}
		}
	}

	computeHierarchyLayout() {
		const s = this.styleOptions.spacingScale;
		const groups = new Map();
		for (const n of this.nodes) {
			if (!groups.has(n.depth)) {
				groups.set(n.depth, []);
			}
			groups.get(n.depth).push(n);
		}
		const depths = Array.from(groups.keys()).sort((a, b) => a - b);

		const maxPerCol = 24;
		const colGap = 320 * s;
		const subColGap = 180 * s;
		const rowGap = 68 * s;

		let currentX = 0;
		for (const d of depths) {
			const list = groups.get(d);
			list.sort((a, b) => a.topDir.localeCompare(b.topDir) || a.path.localeCompare(b.path));
			const subCols = Math.max(1, Math.ceil(list.length / maxPerCol));
			const perSubCol = Math.ceil(list.length / subCols);

			for (let sc = 0; sc < subCols; sc += 1) {
				const slice = list.slice(sc * perSubCol, (sc + 1) * perSubCol);
				const startY = -((slice.length - 1) * rowGap) / 2;
				for (let i = 0; i < slice.length; i += 1) {
					slice[i].x = currentX + sc * subColGap;
					slice[i].y = startY + i * rowGap;
				}
			}
			currentX += (subCols - 1) * subColGap + colGap;
		}
	}

	computeRadialLayout() {
		const s = this.styleOptions.spacingScale;
		const groups = new Map();
		for (const n of this.nodes) {
			if (!groups.has(n.depth)) {
				groups.set(n.depth, []);
			}
			groups.get(n.depth).push(n);
		}
		const depths = Array.from(groups.keys()).sort((a, b) => a - b);
		let prevRadius = 0;
		for (const d of depths) {
			const list = groups.get(d);
			list.sort((a, b) => a.topDir.localeCompare(b.topDir) || a.path.localeCompare(b.path));
			if (list.length === 1 && d === 0) {
				list[0].x = 0;
				list[0].y = 0;
				prevRadius = 110 * s;
				continue;
			}
			const minCirc = list.length * 64 * s;
			const radius = Math.max(prevRadius + 160 * s, minCirc / (Math.PI * 2));
			for (let i = 0; i < list.length; i += 1) {
				const angle = (i / list.length) * Math.PI * 2;
				list[i].x = Math.cos(angle) * radius;
				list[i].y = Math.sin(angle) * radius;
			}
			prevRadius = radius;
		}
	}

	fitToScreen() {
		if (!this.width || this.width <= 1 || !this.height || this.height <= 1) {
			return;
		}
		if (this.nodes.length === 0) {
			this.panX = this.width / 2;
			this.panY = this.height / 2;
			this.zoom = 1;
			if (this.onZoomChange) {
				this.onZoomChange(this.zoom);
			}
			this.render();
			return;
		}
		let minX = Infinity;
		let maxX = -Infinity;
		let minY = Infinity;
		let maxY = -Infinity;
		for (const n of this.nodes) {
			if (n.x - n.radius < minX) { minX = n.x - n.radius; }
			if (n.x + n.radius > maxX) { maxX = n.x + n.radius; }
			if (n.y - n.radius < minY) { minY = n.y - n.radius; }
			if (n.y + n.radius > maxY) { maxY = n.y + n.radius; }
		}
		const spanX = Math.max(160, maxX - minX + 120);
		const spanY = Math.max(160, maxY - minY + 120);
		const scaleX = (this.width * 0.88) / spanX;
		const scaleY = (this.height * 0.88) / spanY;
		this.zoom = Math.min(1.6, Math.max(0.08, Math.min(scaleX, scaleY)));
		const cx = (minX + maxX) / 2;
		const cy = (minY + maxY) / 2;
		this.panX = this.width / 2 - cx * this.zoom;
		this.panY = this.height / 2 - cy * this.zoom;
		if (this.onZoomChange) {
			this.onZoomChange(this.zoom);
		}
		this.render();
	}

	setSelectedNode(path) {
		this.selectedPath = path;
		this.uploadBuffers();
		this.render();
	}

	pickNodeAt(screenX, screenY) {
		const wx = (screenX - this.panX) / this.zoom;
		const wy = (screenY - this.panY) / this.zoom;
		let best = null;
		let bestDist = Infinity;
		for (const n of this.nodes) {
			const d = Math.hypot(n.x - wx, n.y - wy);
			const isCoarse = window.matchMedia && window.matchMedia("(pointer: coarse)").matches;
			const minHitPx = isCoarse ? 24 : 11;
			const hitRadius = Math.max(n.radius * 1.15, minHitPx / this.zoom);
			if (d <= hitRadius && d < bestDist) {
				best = n;
				bestDist = d;
			}
		}
		return best;
	}

	getNodeBasePaletteRgb(node) {
		const pal = this.isDark ? HLJS_PALETTES.dark : HLJS_PALETTES.light;
		const mode = this.styleOptions.nodeColorMode || "category";

		if (mode === "monochrome") {
			return pal.gray;
		}
		if (mode === "category") {
			switch (node.category) {
				case "header": return pal.purple;
				case "source": return pal.blue;
				case "shader": return pal.orange;
				case "build": return pal.green;
				case "python": return pal.lightBlue;
				case "rust": return pal.red;
				case "java": return pal.orange;
				case "javascript": return pal.blue;
				case "manifest": return pal.green;
				default: return pal.gray;
			}
		}
		if (mode === "language") {
			const lang = node.language || "";
			if (lang.includes("Header") || lang.includes("Inline") || lang.includes("Template")) { return pal.purple; }
			if (lang.includes("C++") || lang === "C Source") { return pal.blue; }
			if (lang.includes("Shader")) { return pal.orange; }
			if (lang === "CMake") { return pal.green; }
			if (lang.includes("Python")) { return pal.lightBlue; }
			if (lang.includes("Rust") || lang.includes("JavaScript") || lang.includes("TypeScript")) { return pal.red; }
			return pal.gray;
		}
		if (mode === "topology") {
			if (node.inCycle) { return pal.red; }
			if (node.dependencyCount === 0 && node.dependentCount === 0) { return pal.gray; }
			if (node.isRoot) { return pal.green; }
			if (node.isLeaf) { return pal.orange; }
			return pal.blue;
		}
		if (mode === "depth") {
			if (node.depth === 0) { return pal.green; }
			if (node.depth === 1) { return pal.blue; }
			if (node.depth === 2) { return pal.purple; }
			if (node.depth === 3) { return pal.orange; }
			return pal.red;
		}
		if (mode === "cluster") {
			const cycle = [pal.blue, pal.purple, pal.orange, pal.green, pal.red, pal.lightBlue];
			const idx = Math.floor(hashString(node.clusterKey || "root") * cycle.length) % cycle.length;
			return cycle[idx];
		}
		return pal.gray;
	}

	getLegendModel() {
		const pal = this.isDark ? HLJS_PALETTES.dark : HLJS_PALETTES.light;
		const nodeMode = this.styleOptions.nodeColorMode || "category";
		const edgeMode = this.styleOptions.edgeColorMode || "direction";
		const nodeItems = [];
		const edgeItems = [];

		if (nodeMode === "category") {
			const present = new Set(this.nodes.map((n) => n.category));
			const defs = [
				["header", "Header", pal.purple],
				["source", "C/C++ Source", pal.blue],
				["shader", "Shader", pal.orange],
				["build", "CMake", pal.green],
				["python", "Python", pal.lightBlue],
				["rust", "Rust", pal.red],
				["javascript", "JS/TS", pal.blue],
				["other", "Other", pal.gray]
			];
			for (const [key, label, rgb] of defs) {
				if (present.has(key)) {
					nodeItems.push({ label, color: rgbToCss(rgb), kind: "node" });
				}
			}
		} else if (nodeMode === "language") {
			const defs = [
				["Headers", pal.purple],
				["C/C++ Sources", pal.blue],
				["Shaders", pal.orange],
				["CMake", pal.green],
				["Python", pal.lightBlue],
				["Rust/JS/TS", pal.red]
			];
			for (const [label, rgb] of defs) {
				nodeItems.push({ label, color: rgbToCss(rgb), kind: "node" });
			}
		} else if (nodeMode === "topology") {
			nodeItems.push({ label: "Root", color: rgbToCss(pal.green), kind: "node" });
			nodeItems.push({ label: "Internal", color: rgbToCss(pal.blue), kind: "node" });
			nodeItems.push({ label: "Leaf", color: rgbToCss(pal.orange), kind: "node" });
			nodeItems.push({ label: "Isolated", color: rgbToCss(pal.gray), kind: "node" });
			if (this.nodes.some((n) => n.inCycle)) {
				nodeItems.push({ label: "In Cycle", color: rgbToCss(pal.red), kind: "cycle" });
			}
		} else if (nodeMode === "depth") {
			nodeItems.push({ label: "Depth 0", color: rgbToCss(pal.green), kind: "node" });
			nodeItems.push({ label: "Depth 1", color: rgbToCss(pal.blue), kind: "node" });
			nodeItems.push({ label: "Depth 2", color: rgbToCss(pal.purple), kind: "node" });
			nodeItems.push({ label: "Depth 3", color: rgbToCss(pal.orange), kind: "node" });
			nodeItems.push({ label: "Depth 4+", color: rgbToCss(pal.red), kind: "node" });
		} else if (nodeMode === "cluster") {
			const counts = new Map();
			for (const n of this.nodes) {
				counts.set(n.clusterKey, (counts.get(n.clusterKey) || 0) + 1);
			}
			const top = Array.from(counts.entries()).sort((a, b) => b[1] - a[1]).slice(0, 6);
			const cycle = [pal.blue, pal.purple, pal.orange, pal.green, pal.red, pal.lightBlue];
			for (const [key] of top) {
				const idx = Math.floor(hashString(key) * cycle.length) % cycle.length;
				nodeItems.push({ label: key, color: rgbToCss(cycle[idx]), kind: "node" });
			}
		} else {
			nodeItems.push({ label: "File", color: rgbToCss(pal.gray), kind: "node" });
		}

		nodeItems.push({ label: "Selected", color: rgbToCss(pal.text), kind: "selected" });
		if (nodeMode !== "topology" && this.nodes.some((n) => n.inCycle)) {
			nodeItems.push({ label: "Cycle", color: rgbToCss(pal.red), kind: "cycle" });
		}

		if (edgeMode === "direction") {
			edgeItems.push({ label: "Depends on", color: rgbToCss(pal.blue), kind: "edge" });
			edgeItems.push({ label: "Included by", color: rgbToCss(pal.orange), kind: "edge" });
		} else if (edgeMode === "locality") {
			edgeItems.push({ label: "Same cluster", color: rgbToCss(pal.green), kind: "edge" });
			edgeItems.push({ label: "Cross cluster", color: rgbToCss(pal.purple), kind: "edge" });
			if (this.nodes.some((n) => n.inCycle)) {
				edgeItems.push({ label: "Cycle edge", color: rgbToCss(pal.red), kind: "edge" });
			}
		} else if (edgeMode === "source") {
			edgeItems.push({ label: "Source color", color: rgbToCss(pal.gray), kind: "edge" });
		} else if (edgeMode === "target") {
			edgeItems.push({ label: "Target color", color: rgbToCss(pal.gray), kind: "edge" });
		} else {
			edgeItems.push({ label: "Edge", color: rgbToCss(pal.gray), kind: "edge" });
		}

		return { nodeItems, edgeItems };
	}

	uploadBuffers() {
		if (!this.glReady) {
			return;
		}
		const gl = this.gl;
		const pal = this.isDark ? HLJS_PALETTES.dark : HLJS_PALETTES.light;

		const focusPath = this.selectedPath || this.hoveredPath;
		const focusNode = focusPath ? this.nodeByPath.get(focusPath) : null;
		const outSet = new Set(focusNode ? focusNode.dependencies : []);
		const inSet = new Set(focusNode ? focusNode.includedBy : []);

		const nodeScale = this.styleOptions.nodeScale;
		const neededNodeFloats = this.nodes.length * 12;
		if (!this.nodeDataBuffer || this.nodeDataBuffer.length !== neededNodeFloats) {
			this.nodeDataBuffer = new Float32Array(neededNodeFloats);
		}
		const nodeData = this.nodeDataBuffer;
		for (let i = 0; i < this.nodes.length; i += 1) {
			const n = this.nodes[i];
			const off = i * 12;
			nodeData[off] = n.x;
			nodeData[off + 1] = n.y;
			nodeData[off + 2] = n.radius * nodeScale;

			const baseRgb = this.getNodeBasePaletteRgb(n);
			let fill = [baseRgb[0], baseRgb[1], baseRgb[2], 0.88];
			let border = [baseRgb[0], baseRgb[1], baseRgb[2], 1.0];

			if (n.path === this.selectedPath) {
				fill = [pal.text[0], pal.text[1], pal.text[2], 1.0];
				border = [pal.text[0], pal.text[1], pal.text[2], 1.0];
			} else if (n.path === this.hoveredPath) {
				fill = [baseRgb[0], baseRgb[1], baseRgb[2], 1.0];
				border = [pal.text[0], pal.text[1], pal.text[2], 1.0];
			} else if (outSet.has(n.path) || inSet.has(n.path)) {
				fill = [baseRgb[0], baseRgb[1], baseRgb[2], 0.96];
				border = [pal.text[0], pal.text[1], pal.text[2], 0.95];
			} else if (focusPath) {
				fill = [baseRgb[0], baseRgb[1], baseRgb[2], 0.18];
				border = [baseRgb[0], baseRgb[1], baseRgb[2], 0.28];
			}

			if (n.inCycle) {
				border = [pal.red[0], pal.red[1], pal.red[2], focusPath && !outSet.has(n.path) && !inSet.has(n.path) && n.path !== focusPath ? 0.35 : 1.0];
			}

			let flags = 0;
			if (n.path === this.selectedPath) { flags |= 1; }
			if (n.path === this.hoveredPath) { flags |= 2; }
			if (n.inCycle) { flags |= 4; }

			nodeData[off + 3] = fill[0];
			nodeData[off + 4] = fill[1];
			nodeData[off + 5] = fill[2];
			nodeData[off + 6] = fill[3];
			nodeData[off + 7] = border[0];
			nodeData[off + 8] = border[1];
			nodeData[off + 9] = border[2];
			nodeData[off + 10] = border[3];
			nodeData[off + 11] = flags;
		}

		gl.bindBuffer(gl.ARRAY_BUFFER, this.nodeInstanceBuf);
		gl.bufferData(gl.ARRAY_BUFFER, nodeData, gl.DYNAMIC_DRAW);

		const baseEdgeAlpha = this.styleOptions.edgeAlpha;
		const allowArrows = this.styleOptions.showArrows;
		const focusEdgesOnly = this.styleOptions.focusEdgesOnly;
		const edgeMode = this.styleOptions.edgeColorMode || "direction";

		const neededEdgeFloats = this.edges.length * 12;
		const neededArrowFloats = this.edges.length * 9;
		if (!this.edgeDataBuffer || this.edgeDataBuffer.length !== neededEdgeFloats) {
			this.edgeDataBuffer = new Float32Array(neededEdgeFloats);
		}
		if (!this.arrowDataBuffer || this.arrowDataBuffer.length !== neededArrowFloats) {
			this.arrowDataBuffer = new Float32Array(neededArrowFloats);
		}
		const edgeData = this.edgeDataBuffer;
		const arrowData = this.arrowDataBuffer;
		let visibleEdgeCount = 0;
		let arrowCount = 0;

		for (let i = 0; i < this.edges.length; i += 1) {
			const e = this.edges[i];
			const a = this.nodeByPath.get(e.from);
			const b = this.nodeByPath.get(e.to);
			if (!a || !b) {
				continue;
			}

			const isOutgoing = focusPath && e.from === focusPath;
			const isIncoming = focusPath && e.to === focusPath;
			if (focusEdgesOnly && !isOutgoing && !isIncoming) {
				continue;
			}

			const dx = b.x - a.x;
			const dy = b.y - a.y;
			const dist = Math.max(1.0, Math.hypot(dx, dy));
			const nx = dx / dist;
			const ny = dy / dist;
			const px = -ny;
			const py = nx;
			const curveOffset = Math.min(54.0, dist * 0.14);

			const c1x = a.x + dx * 0.33 + px * curveOffset;
			const c1y = a.y + dy * 0.33 + py * curveOffset;
			const c2x = a.x + dx * 0.67 + px * curveOffset;
			const c2y = a.y + dy * 0.67 + py * curveOffset;

			let baseRgb = pal.gray;
			if (edgeMode === "locality") {
				if (a.inCycle && b.inCycle) {
					baseRgb = pal.red;
				} else if (a.clusterKey === b.clusterKey) {
					baseRgb = pal.green;
				} else {
					baseRgb = pal.purple;
				}
			} else if (edgeMode === "source") {
				baseRgb = this.getNodeBasePaletteRgb(a);
			} else if (edgeMode === "target") {
				baseRgb = this.getNodeBasePaletteRgb(b);
			}

			let col = [baseRgb[0], baseRgb[1], baseRgb[2], baseEdgeAlpha];
			let showArrow = allowArrows && !focusPath && baseEdgeAlpha >= 0.05;

			if (focusPath) {
				if (isOutgoing) {
					const outRgb = edgeMode === "direction" ? pal.blue : baseRgb;
					col = [outRgb[0], outRgb[1], outRgb[2], 0.94];
					showArrow = allowArrows;
				} else if (isIncoming) {
					const inRgb = edgeMode === "direction" ? pal.orange : baseRgb;
					col = [inRgb[0], inRgb[1], inRgb[2], 0.88];
					showArrow = allowArrows;
				} else {
					col = [baseRgb[0], baseRgb[1], baseRgb[2], baseEdgeAlpha * 0.14];
					showArrow = false;
				}
			}

			const off = visibleEdgeCount * 12;
			edgeData[off] = a.x;
			edgeData[off + 1] = a.y;
			edgeData[off + 2] = c1x;
			edgeData[off + 3] = c1y;
			edgeData[off + 4] = c2x;
			edgeData[off + 5] = c2y;
			edgeData[off + 6] = b.x;
			edgeData[off + 7] = b.y;
			edgeData[off + 8] = col[0];
			edgeData[off + 9] = col[1];
			edgeData[off + 10] = col[2];
			edgeData[off + 11] = col[3];
			visibleEdgeCount += 1;

			if (showArrow) {
				const tx = b.x - c2x;
				const ty = b.y - c2y;
				const tLen = Math.max(1.0, Math.hypot(tx, ty));
				const tnx = tx / tLen;
				const tny = ty / tLen;
				const tipX = b.x - tnx * (b.radius * nodeScale + 2.0);
				const tipY = b.y - tny * (b.radius * nodeScale + 2.0);
				const aOff = arrowCount * 9;
				arrowData[aOff] = tipX;
				arrowData[aOff + 1] = tipY;
				arrowData[aOff + 2] = tnx;
				arrowData[aOff + 3] = tny;
				arrowData[aOff + 4] = focusPath ? 9.5 : 6.5;
				arrowData[aOff + 5] = col[0];
				arrowData[aOff + 6] = col[1];
				arrowData[aOff + 7] = col[2];
				arrowData[aOff + 8] = Math.min(1.0, col[3] * 1.4);
				arrowCount += 1;
			}
		}

		this.visibleEdgeCount = visibleEdgeCount;
		this.arrowCount = arrowCount;

		gl.bindBuffer(gl.ARRAY_BUFFER, this.edgeInstanceBuf);
		gl.bufferData(gl.ARRAY_BUFFER, edgeData.subarray(0, visibleEdgeCount * 12), gl.DYNAMIC_DRAW);

		gl.bindBuffer(gl.ARRAY_BUFFER, this.arrowInstanceBuf);
		gl.bufferData(gl.ARRAY_BUFFER, arrowData.subarray(0, arrowCount * 9), gl.DYNAMIC_DRAW);
	}

	render() {
		if (this.glReady) {
			const gl = this.gl;
			if (this.isDark) {
				gl.clearColor(0.051, 0.059, 0.071, 1.0);
			} else {
				gl.clearColor(1.0, 1.0, 1.0, 1.0);
			}
			gl.clear(gl.COLOR_BUFFER_BIT);

			if (this.visibleEdgeCount > 0) {
				gl.useProgram(this.edgeProg);
				gl.uniform2f(this.edgeUniforms.uResolution, this.width, this.height);
				gl.uniform2f(this.edgeUniforms.uPan, this.panX, this.panY);
				gl.uniform1f(this.edgeUniforms.uZoom, this.zoom);
				gl.bindVertexArray(this.edgeVao);
				gl.drawArraysInstanced(gl.LINE_STRIP, 0, this.edgeSegments + 1, this.visibleEdgeCount);
			}

			if (this.arrowCount > 0) {
				gl.useProgram(this.arrowProg);
				gl.uniform2f(this.arrowUniforms.uResolution, this.width, this.height);
				gl.uniform2f(this.arrowUniforms.uPan, this.panX, this.panY);
				gl.uniform1f(this.arrowUniforms.uZoom, this.zoom);
				gl.bindVertexArray(this.arrowVao);
				gl.drawArraysInstanced(gl.TRIANGLES, 0, 3, this.arrowCount);
			}

			if (this.nodes.length > 0) {
				gl.useProgram(this.nodeProg);
				gl.uniform2f(this.nodeUniforms.uResolution, this.width, this.height);
				gl.uniform2f(this.nodeUniforms.uPan, this.panX, this.panY);
				gl.uniform1f(this.nodeUniforms.uZoom, this.zoom);
				gl.bindVertexArray(this.nodeVao);
				gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, this.nodes.length);
			}
			gl.bindVertexArray(null);
		}

		this.renderLabels();
	}

	renderLabels() {
		const ctx = this.labelCtx;
		ctx.save();
		ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
		ctx.clearRect(0, 0, this.width, this.height);

		if (!this.glReady && this.nodes.length > 0) {
			ctx.save();
			ctx.translate(this.panX, this.panY);
			ctx.scale(this.zoom, this.zoom);
			const edgeAlpha = Math.max(0.05, this.styleOptions.edgeAlpha);
			ctx.lineWidth = 1 / Math.max(this.zoom, 0.25);
			ctx.strokeStyle = this.isDark ? `rgba(139, 148, 158, ${edgeAlpha})` : `rgba(87, 96, 106, ${edgeAlpha})`;
			for (const e of this.edges) {
				const a = this.nodeByPath.get(e.from);
				const b = this.nodeByPath.get(e.to);
				if (!a || !b) {
					continue;
				}
				ctx.beginPath();
				ctx.moveTo(a.x, a.y);
				ctx.lineTo(b.x, b.y);
				ctx.stroke();
			}
			const nodeScale = this.styleOptions.nodeScale;
			for (const n of this.nodes) {
				const r = n.radius * nodeScale;
				const rgb = this.getNodeBasePaletteRgb(n);
				ctx.fillStyle = rgbToCss(rgb, n.path === this.selectedPath ? 1 : 0.88);
				ctx.beginPath();
				ctx.arc(n.x, n.y, r, 0, Math.PI * 2);
				ctx.fill();
			}
			ctx.restore();
		}

		if (this.styleOptions.showClusters && this.clusters.length > 0) {
			ctx.font = "600 11px -apple-system, BlinkMacSystemFont, sans-serif";
			ctx.textBaseline = "top";
			for (const c of this.clusters) {
				const sx = c.x * this.zoom + this.panX;
				const sy = c.y * this.zoom + this.panY;
				const sw = c.w * this.zoom;
				const sh = c.h * this.zoom;
				if (sx + sw < 0 || sx > this.width || sy + sh < 0 || sy > this.height) {
					continue;
				}
				ctx.strokeStyle = this.isDark ? "rgba(75, 85, 99, 0.45)" : "rgba(156, 163, 175, 0.55)";
				ctx.lineWidth = 1;
				ctx.strokeRect(sx, sy, sw, sh);
				if (sw > 48) {
					ctx.fillStyle = this.isDark ? "rgba(156, 163, 175, 0.85)" : "rgba(55, 65, 81, 0.85)";
					ctx.fillText(`${c.name} (${c.count})`, sx + 6, sy + 5);
				}
			}
		}

		if (!this.styleOptions.showLabels) {
			ctx.restore();
			return;
		}

		const focusPath = this.selectedPath || this.hoveredPath;
		const focusNode = focusPath ? this.nodeByPath.get(focusPath) : null;
		const relatedSet = new Set(focusNode ? [focusNode.path, ...focusNode.dependencies, ...focusNode.includedBy] : []);

		const spacingRef = 120.0 * this.styleOptions.spacingScale;
		const getPriority = (n) => {
			const tier = n.path === focusPath ? 3 : relatedSet.has(n.path) ? 2 : 0;
			const proxScore = focusNode
				? 1.0 / (1.0 + Math.hypot(n.x - focusNode.x, n.y - focusNode.y) / spacingRef)
				: 0.0;
			const connScore = Math.log1p(n.dependentCount + n.dependencyCount);
			const sizeScore = n.radius / 18.0;
			return {
				tier,
				score: proxScore * 3.0 + connScore * 1.5 + sizeScore
			};
		};

		const ordered = this.nodes.slice().sort((a, b) => {
			const pa = getPriority(a);
			const pb = getPriority(b);
			if (pa.tier !== pb.tier) {
				return pb.tier - pa.tier;
			}
			if (pb.score !== pa.score) {
				return pb.score - pa.score;
			}
			return (b.dependentCount + b.dependencyCount) - (a.dependentCount + a.dependencyCount);
		});

		ctx.font = "11px ui-monospace, SFMono-Regular, Menlo, Consolas, monospace";
		ctx.textBaseline = "middle";

		const placedBoxes = [];
		const toDraw = [];
		const nodeScale = this.styleOptions.nodeScale;
		const bgFill = this.isDark ? "rgba(13, 15, 18, 0.82)" : "rgba(255, 255, 255, 0.86)";

		for (const n of ordered) {
			const isRelated = relatedSet.has(n.path);
			if (this.zoom < 0.25 && !isRelated) {
				continue;
			}
			if (focusPath && !isRelated && this.zoom < 0.55) {
				continue;
			}

			const sx = n.x * this.zoom + this.panX;
			const sy = n.y * this.zoom + this.panY;
			if (sx < -140 || sx > this.width + 140 || sy < -24 || sy > this.height + 24) {
				continue;
			}

			const labelX = sx + n.radius * nodeScale * this.zoom + 6;
			if (n.labelWidth === undefined) {
				n.labelWidth = ctx.measureText(n.name).width + 6;
			}
			const labelW = n.labelWidth;
			const labelH = 15;
			const box = { x1: labelX - 3, y1: sy - 7.5, x2: labelX + labelW, y2: sy + 7.5 };

			if (!isRelated) {
				let overlaps = false;
				for (let i = 0; i < placedBoxes.length; i += 1) {
					const b = placedBoxes[i];
					if (box.x1 < b.x2 && box.x2 > b.x1 && box.y1 < b.y2 && box.y2 > b.y1) {
						overlaps = true;
						break;
					}
				}
				if (overlaps) {
					continue;
				}
			}

			placedBoxes.push(box);
			toDraw.push({ n, isRelated, labelX, sy, labelW, labelH, box });
		}

		for (let i = toDraw.length - 1; i >= 0; i -= 1) {
			const item = toDraw[i];
			ctx.fillStyle = bgFill;
			ctx.fillRect(item.box.x1, item.box.y1, item.labelW, item.labelH);

			if (this.isDark) {
				ctx.fillStyle = item.isRelated || !focusPath ? "#e5e7eb" : "rgba(156, 163, 175, 0.5)";
			} else {
				ctx.fillStyle = item.isRelated || !focusPath ? "#111827" : "rgba(107, 114, 128, 0.5)";
			}
			ctx.fillText(item.n.name, item.labelX, item.sy);
		}
		ctx.restore();
	}
}
