/* The browser's side of strata.web: it lends the graphics card. What is drawn, and in which order, is decided in Foundation. */
const SCREEN = `#version 300 es
out vec2 spot;
void main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; spot = p; gl_Position = vec4(p * 2.0 - 1.0, 0, 1); }`

const LAST = `#version 300 es
precision highp float;
precision highp sampler2D;
uniform sampler2D picture;
out vec4 result;
void main() { ivec2 p = ivec2(gl_FragCoord.xy); result = vec4(texelFetch(picture, ivec2(p.x, textureSize(picture, 0).y - 1 - p.y), 0).rgb, 1); }`

/* Returns the functions that the program imports. `memory` gives the memory of the program once it runs. `photos` has the three pictures
   of every material that is not painted: color, slope with roughness in blue, and how open it is. */
export function browser(gl, shaders, memory, photos = []) {
  for (const name of ['EXT_color_buffer_float', 'EXT_color_buffer_half_float', 'OES_texture_float_linear']) gl.getExtension(name)
  const sharp = gl.getExtension('EXT_texture_filter_anisotropic')
  const programs = [null], images = [null], targets = [null], meshes = [null], given = new Map(), names = new Map(), empty = gl.createVertexArray(), batch = gl.createBuffer()
  const blocks = [gl.createBuffer(), gl.createBuffer()]
  let current
  const bytes = () => new Uint8Array(memory().buffer), floats = (at, count) => new Float32Array(memory().buffer, at, count)
  const text = at => { const all = bytes(); let end = at; while (all[end]) end++; return new TextDecoder().decode(all.subarray(at, end)) }
  const name = at => { let found = names.get(at); if (found === undefined) names.set(at, found = text(at)); return found }
  const place = at => { const n = name(at); if (!(n in current.places)) current.places[n] = gl.getUniformLocation(current.program, n) || gl.getUniformLocation(current.program, n + '[0]'); return current.places[n] }
  const source = (n, end) => {
    if (n === 'screen' && end === '.vert') return SCREEN
    const [base, ...defines] = n.split('+'), found = shaders[base + end] || shaders[base]
    if (!found) throw new Error('No shader is called ' + base)
    return found.replace('#define WEB\n', '#define WEB\n' + defines.map(d => `#define ${d}\n`).join(''))
  }
  gl.bindBuffer(gl.UNIFORM_BUFFER, blocks[0]); gl.bufferData(gl.UNIFORM_BUFFER, 576, gl.DYNAMIC_DRAW)
  gl.bindBuffer(gl.UNIFORM_BUFFER, blocks[1]); gl.bufferData(gl.UNIFORM_BUFFER, 16 + 95 * 48, gl.DYNAMIC_DRAW)
  gl.bindBufferBase(gl.UNIFORM_BUFFER, 0, blocks[0]); gl.bindBufferBase(gl.UNIFORM_BUFFER, 1, blocks[1])
  gl.bindBuffer(gl.ARRAY_BUFFER, batch); gl.bufferData(gl.ARRAY_BUFFER, 200 * 48, gl.STREAM_DRAW)
  gl.frontFace(gl.CW); gl.clearDepth(0); gl.clearColor(0, 0, 0, 0)

  const link = (what, vertex, fragment) => {
    const program = gl.createProgram()
    for (const [kind, code] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
      const shader = gl.createShader(kind); gl.shaderSource(shader, code); gl.compileShader(shader); gl.attachShader(program, shader)
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(what + ': ' + gl.getShaderInfoLog(shader))
    }
    gl.linkProgram(program)
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(`${what} do not link: ${gl.getProgramInfoLog(program) || (gl.isContextLost() ? 'the graphics card was lost' : 'the driver gives no reason')}`)
    return program
  }
  const final = link('screen and last', SCREEN, LAST)

  /* Before each draw, every image that the program reads takes the place it had when the program was linked. */
  const ready = () => { for (const s of current.samplers) { const image = images[given.get(s.name)]; gl.activeTexture(gl.TEXTURE0 + s.unit); gl.bindTexture(s.kind, image && image.kind === s.kind ? image.texture : null) } }
  const FORMATS = [
    ['RGBA16F', 'LINEAR', 0], ['RGBA8', 'NEAREST', 0], ['DEPTH_COMPONENT32F', 'NEAREST', 0], ['DEPTH_COMPONENT32F', 'LINEAR', 0], ['DEPTH_COMPONENT32F', 'LINEAR', 0],
    ['R11F_G11F_B10F', 'NEAREST', 0], ['RGBA8', 'LINEAR', 1], ['RGBA8', 'LINEAR', 1], ['RGBA16F', 'LINEAR', 0]]

  return {
    js_source(at, body) { shaders[text(at)] = shaders.bind + text(body) },
    js_program(vertex, fragment) {
      const v = text(vertex), f = text(fragment), program = link(v + ' and ' + f, source(v, '.vert'), source(f, '.frag'))
      gl.useProgram(program)
      const samplers = [], kinds = { [gl.SAMPLER_2D]: gl.TEXTURE_2D, [gl.SAMPLER_2D_SHADOW]: gl.TEXTURE_2D, [gl.SAMPLER_2D_ARRAY]: gl.TEXTURE_2D_ARRAY, [gl.SAMPLER_2D_ARRAY_SHADOW]: gl.TEXTURE_2D_ARRAY }
      for (let i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS); i++) {
        const one = gl.getActiveUniform(program, i)
        if (kinds[one.type]) { gl.uniform1i(gl.getUniformLocation(program, one.name), samplers.length); samplers.push({ name: one.name, unit: samplers.length, kind: kinds[one.type] }) }
      }
      for (const [i, n] of ['Frame', 'Lamps'].entries()) { const at = gl.getUniformBlockIndex(program, n); if (at !== gl.INVALID_INDEX) gl.uniformBlockBinding(program, at, i) }
      return programs.push({ program, samplers, places: {} }) - 1
    },
    js_use(which) { current = programs[which]; gl.useProgram(current.program) },
    js_block(which, at, count) { gl.bindBuffer(gl.UNIFORM_BUFFER, blocks[which]); gl.bufferSubData(gl.UNIFORM_BUFFER, 0, floats(at, count)) },
    js_list(n, at, count) { const l = place(n); if (l) gl.uniform4fv(l, floats(at, count * 4)) },
    js_matrix(n, at) { const l = place(n); if (l) gl.uniformMatrix4fv(l, false, floats(at, 16)) },
    js_modes(x, y, z, w) { if (current.modes === undefined) current.modes = gl.getUniformLocation(current.program, 'modes'); if (current.modes) gl.uniform4i(current.modes, x, y, z, w) },
    js_give(n, image) { given.set(name(n), image) },
    js_image(old, kind, w, h, layers) {
      if (old) gl.deleteTexture(images[old].texture)
      const [format, filter, repeats] = FORMATS[kind], shape = kind === 4 || kind === 6 ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, texture = gl.createTexture()
      gl.activeTexture(gl.TEXTURE15); gl.bindTexture(shape, texture)
      const levels = repeats ? Math.floor(Math.log2(Math.max(w, h))) + 1 : 1
      if (shape === gl.TEXTURE_2D) gl.texStorage2D(shape, levels, gl[format], w, h); else gl.texStorage3D(shape, levels, gl[format], w, h, layers)
      gl.texParameteri(shape, gl.TEXTURE_MIN_FILTER, repeats ? gl.LINEAR_MIPMAP_LINEAR : gl[filter]); gl.texParameteri(shape, gl.TEXTURE_MAG_FILTER, gl[filter])
      gl.texParameteri(shape, gl.TEXTURE_WRAP_S, repeats || kind === 8 ? gl.REPEAT : gl.CLAMP_TO_EDGE); gl.texParameteri(shape, gl.TEXTURE_WRAP_T, repeats ? gl.REPEAT : gl.CLAMP_TO_EDGE)
      if (repeats && sharp) gl.texParameteri(shape, sharp.TEXTURE_MAX_ANISOTROPY_EXT, 8)
      if (kind === 3 || kind === 4) { gl.texParameteri(shape, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE); gl.texParameteri(shape, gl.TEXTURE_COMPARE_FUNC, gl.GEQUAL) }
      const image = { texture, kind: shape }
      if (old) { images[old] = image; return old }
      return images.push(image) - 1
    },
    js_target(old, a, b, c, d, depth, layer) {
      if (old) gl.deleteFramebuffer(targets[old].frame)
      const frame = gl.createFramebuffer(), colors = [a, b, c, d].filter(Boolean)
      gl.bindFramebuffer(gl.FRAMEBUFFER, frame)
      const attach = (where, which) => { const image = images[which]; if (image.kind === gl.TEXTURE_2D) gl.framebufferTexture2D(gl.FRAMEBUFFER, where, gl.TEXTURE_2D, image.texture, 0); else gl.framebufferTextureLayer(gl.FRAMEBUFFER, where, image.texture, 0, layer) }
      colors.forEach((which, i) => attach(gl.COLOR_ATTACHMENT0 + i, which))
      if (depth) attach(gl.DEPTH_ATTACHMENT, depth)
      gl.drawBuffers(colors.length ? colors.map((_, i) => gl.COLOR_ATTACHMENT0 + i) : [gl.NONE])
      if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new Error('This graphics card cannot draw into the images of the scene')
      const made = { frame, first: a }
      if (old) { targets[old] = made; return old }
      return targets.push(made) - 1
    },
    js_bind(target, w, h, clear) { gl.bindFramebuffer(gl.FRAMEBUFFER, targets[target].frame); gl.viewport(0, 0, w, h); if (clear) { gl.depthMask(true); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT) } },
    js_state(depth, write, blend, cull) {
      for (const [on, what] of [[depth, gl.DEPTH_TEST], [blend, gl.BLEND], [cull, gl.CULL_FACE]]) on ? gl.enable(what) : gl.disable(what)
      gl.depthFunc(gl.GEQUAL); gl.depthMask(!!write)
      /* The third way of blending leaves the fourth value of the target as it was. */
      if (blend === 3) gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE); else if (blend) gl.blendFunc(gl.ONE, blend === 1 ? gl.ONE_MINUS_SRC_ALPHA : gl.ONE)
    },
    js_photo(old, material, part) {
      const picture = photos[material]?.[part]
      if (old) { gl.deleteTexture(images[old].texture); images[old] = null }
      if (!picture) return 0
      const texture = gl.createTexture()
      gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, texture)
      gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE)
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, picture)
      gl.generateMipmap(gl.TEXTURE_2D)
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR)
      const image = { texture, kind: gl.TEXTURE_2D }
      if (old) { images[old] = image; return old }
      return images.push(image) - 1
    },
    js_mips(which) { const image = images[which]; gl.activeTexture(gl.TEXTURE15); gl.bindTexture(image.kind, image.texture); gl.generateMipmap(image.kind) },
    js_mesh(points, count, order, used) {
      const array = gl.createVertexArray(), buffers = [gl.createBuffer(), gl.createBuffer()]
      gl.bindVertexArray(array); gl.bindBuffer(gl.ARRAY_BUFFER, buffers[0]); gl.bufferData(gl.ARRAY_BUFFER, bytes().subarray(points, points + count * 24), gl.STATIC_DRAW)
      gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0); gl.vertexAttribPointer(1, 4, gl.BYTE, true, 24, 12); gl.vertexAttribPointer(2, 4, gl.UNSIGNED_BYTE, true, 24, 16); gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, false, 24, 20)
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[1]); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array(memory().buffer, order, used), gl.STATIC_DRAW)
      gl.bindBuffer(gl.ARRAY_BUFFER, batch)
      for (let i = 0; i < 7; i++) { gl.enableVertexAttribArray(i); if (i > 3) { gl.vertexAttribPointer(i, 4, gl.FLOAT, false, 48, (i - 4) * 16); gl.vertexAttribDivisor(i, 1) } }
      gl.bindVertexArray(null)
      return meshes.push({ array, buffers, used }) - 1
    },
    js_drop(which) { const m = meshes[which]; if (!m) return; gl.deleteVertexArray(m.array); for (const b of m.buffers) gl.deleteBuffer(b); meshes[which] = null },
    js_copies(at, count) { gl.bindBuffer(gl.ARRAY_BUFFER, batch); gl.bufferData(gl.ARRAY_BUFFER, 200 * 48, gl.STREAM_DRAW); gl.bufferSubData(gl.ARRAY_BUFFER, 0, floats(at, count)) },
    js_draw(which, copies) { const m = meshes[which]; if (!m) return; ready(); gl.bindVertexArray(m.array); gl.drawElementsInstanced(gl.TRIANGLES, m.used, gl.UNSIGNED_INT, 0, copies) },
    js_triangle() { ready(); gl.bindVertexArray(empty); gl.drawArrays(gl.TRIANGLES, 0, 3) },
    js_show(target, w, h) {
      /* The first row of the picture is the top one, so it turns around here. Some phones turn a blit wrongly, a draw never. */
      gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, w, h); gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.CULL_FACE)
      gl.useProgram(final); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, images[targets[target].first].texture); gl.bindVertexArray(empty); gl.drawArrays(gl.TRIANGLES, 0, 3)
    }
  }
}
