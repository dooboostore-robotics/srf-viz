var B=`
uniform vec4 frame;   // x y yaw z
uniform vec4 camera;  // tx ty yaw pitch
uniform vec4 lens;    // distance · k (= min(w, h) * 0.95) · w · h  (CSS px)
varying vec4 tint;
vec4 project(vec3 position) {
  float c0 = cos(frame.z), s0 = sin(frame.z);
  vec3 p = vec3(frame.x + c0 * position.x - s0 * position.y, frame.y + s0 * position.x + c0 * position.y, frame.w + position.z);
  float dx = p.x - camera.x, dy = p.y - camera.y;
  float cy = cos(camera.z), sy = sin(camera.z), cp = cos(camera.w), sp = sin(camera.w);
  float rx = cy * dx + sy * dy, ry = -sy * dx + cy * dy;
  float depth = ry * sp - p.z * cp + lens.x;
  const float n = 0.08, f = 500.0;
  return vec4(2.0 * lens.y * rx / lens.z, 2.0 * lens.y * (ry * cp + p.z * sp) / lens.w - 0.12 * depth,
              depth * (f + n) / (f - n) - 2.0 * f * n / (f - n), depth);
}`,O=`
attribute vec3 position;
attribute vec4 color;
uniform vec4 size;    // k min max · 화면 배율 (devicePixelRatio)
${B}
void main() {
  gl_Position = project(position);
  gl_PointSize = clamp(size.x / gl_Position.w, size.y, size.z) * size.w;
  tint = vec4(color.rgb * color.a, color.a);
}`,G="precision mediump float; varying vec4 tint; uniform float soft; void main() { gl_FragColor = tint * (soft > 0.5 ? clamp(1.0 - 2.0 * distance(gl_PointCoord, vec2(0.5)), 0.0, 1.0) : 1.0); }",I=`
attribute vec3 position;  // 칸
attribute vec4 color;     // r g b · 면 (0..5 = -x +x -y +y -z +z)
attribute vec2 corner;
uniform float box;
varying vec2 inside;      // 면 안의 자리 0..1
${B}
void main() {
  float side = floor(color.a * 255.0 + 0.5), axis = floor(side / 2.0), plus = side - axis * 2.0;
  vec2 q = plus > 0.5 ? corner : corner.yx;
  vec3 at = position + (axis < 0.5 ? vec3(plus, q) : axis < 1.5 ? vec3(q.y, plus, q.x) : vec3(q, plus));
  gl_Position = project(at * box);
  float shade = axis < 0.5 ? mix(0.80, 0.88, plus) : axis < 1.5 ? mix(0.72, 0.94, plus) : mix(0.60, 1.0, plus);  // 면마다 약한 음영 — src/core/point_boxes.cpp 와 같다
  tint = vec4(color.rgb * shade, 1.0);
  inside = corner;
}`,N=`#extension GL_OES_standard_derivatives : enable
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec4 tint;
varying vec2 inside;
uniform float rims;
void main() {
  gl_FragColor = tint;
#ifdef GL_OES_standard_derivatives
  vec2 dx = dFdx(inside), dy = dFdy(inside);
  vec2 perPixel = vec2(length(vec2(dx.x, dy.x)), length(vec2(dx.y, dy.y)));
  float narrow = 1.0 / max(perPixel.x, perPixel.y);  // 화면에서 면의 좁은 쪽 폭 (px)
  vec2 toEdge = min(inside, 1.0 - inside) / perPixel;
  if (min(toEdge.x, toEdge.y) < max(0.5, 0.015 * narrow)) gl_FragColor.rgb *= 1.0 - 0.35 * rims * smoothstep(3.0, 6.0, narrow);
#endif
}`,M=1e4;function D(o,e,b){let f=o.createProgram();for(let[g,u]of[[o.VERTEX_SHADER,e],[o.FRAGMENT_SHADER,b]]){let l=o.createShader(g);if(o.shaderSource(l,u),o.compileShader(l),!o.getShaderParameter(l,o.COMPILE_STATUS))throw new Error(o.getShaderInfoLog(l)??"");o.attachShader(f,l)}if(o.linkProgram(f),!o.getProgramParameter(f,o.LINK_STATUS))throw new Error(o.getProgramInfoLog(f)??"");return f}function W(){let o=document.createElement("canvas"),e=o.getContext("webgl",{alpha:!0,premultipliedAlpha:!0,antialias:!1,depth:!0});if(!e)return null;let b=!1;o.addEventListener("webglcontextlost",r=>{r.preventDefault(),b=!0});let f=(r,t)=>{let n=D(e,r,t),a={},i={};for(let c of["position","color","corner"])a[c]=e.getAttribLocation(n,c);for(let c of["frame","camera","lens","size","soft","box","rims"])i[c]=e.getUniformLocation(n,c);return{program:n,at:a,u:i}},g=e.getExtension("ANGLE_instanced_arrays");e.getExtension("OES_standard_derivatives");let u,l;try{u=f(O,G),g&&(l=f(I,N))}catch(r){return console.warn("3D points: no WebGL shader, drawing on the CPU",r),null}let m=(r,t)=>{e.bindBuffer(e.ARRAY_BUFFER,r),e.bufferData(e.ARRAY_BUFFER,t,e.STATIC_DRAW)},y=new Map,_=r=>{let t=y.get(r.key);return t||y.set(r.key,t={position:e.createBuffer(),colors:e.createBuffer()}),t.xyz===r.xyz&&t.color===r.color||(m(t.position,r.xyz),m(t.colors,r.color),t.xyz=r.xyz,t.color=r.color),t},h=new Map,s=e.createBuffer();m(s,new Float32Array([0,0,1,0,0,1,1,1]));let d=null,P=()=>{let r=new Worker(new URL("./point_boxes.js",import.meta.url),{type:"module"});return r.onerror=t=>console.warn("3D boxes: failed, drawing points",t.message),r.onmessage=({data:t})=>{let n=h.get(t.key);n&&(Object.assign(n,n.asked,{asked:null,size:t.boxes.size,count:t.boxes.count}),m(n.position,t.boxes.cell),m(n.colors,t.boxes.color))},r},A=(r,t)=>{let n=r.key+" "+(t??""),a=performance.now(),i=h.get(n);if(!i){for(let[R,x]of h)a-x.at>M&&(e.deleteBuffer(x.position),e.deleteBuffer(x.colors),h.delete(R));h.set(n,i={position:e.createBuffer(),colors:e.createBuffer(),at:a,count:0,asked:null})}i.at=a;let c=r.boxSize||0,v=r.minPoints||1;return!i.asked&&(i.xyz!==r.xyz||i.color!==r.color||i.boxSize!==c||i.minPoints!==v)&&(d??=P(),i.asked={xyz:r.xyz,color:r.color,boxSize:c,minPoints:v},d.postMessage({key:n,xyz:r.xyz,color:r.color,channels:r.channels||3,count:Math.min(r.solid??r.count,r.count),size:c,minPoints:v})),i.size?i:null},p=(r,t,n,a,i,c=0)=>{e.bindBuffer(e.ARRAY_BUFFER,t),e.enableVertexAttribArray(r),e.vertexAttribPointer(r,n,a,i,0,0),g?.vertexAttribDivisorANGLE(r,c)};return console.info("3D points: WebGL",e.getParameter(e.VERSION)),(r,t,n)=>{if(b||e.isContextLost())return!1;if(!t.count)return!0;let a=(t.style==="Boxes"||t.style==="Voxels")&&l?A(t,n.robot):null,i=window.devicePixelRatio||1,c=Math.max(1,Math.floor(n.width*i)),v=Math.max(1,Math.floor(n.height*i));(o.width!==c||o.height!==v)&&(o.width=c,o.height=v),e.viewport(0,0,c,v),e.clearColor(0,0,0,0),e.clear(e.COLOR_BUFFER_BIT|e.DEPTH_BUFFER_BIT),e.enable(e.DEPTH_TEST),e.enable(e.BLEND),e.blendFunc(e.ONE,e.ONE_MINUS_SRC_ALPHA);let{program:R,at:x,u:w}=a?l:u;e.useProgram(R);let S=t.frame||{},z=n.camera;if(e.uniform4f(w.frame,S.x||0,S.y||0,S.yaw||0,(S.z||0)-(z.tz||0)),e.uniform4f(w.camera,z.tx,z.ty,z.yaw,z.pitch),e.uniform4f(w.lens,z.distance,Math.min(n.width,n.height)*.95,n.width,n.height),a)p(x.position,a.position,3,e.FLOAT,!1,1),p(x.color,a.colors,4,e.UNSIGNED_BYTE,!0,1),p(x.corner,s,2,e.FLOAT,!1),e.uniform1f(w.box,a.size),e.uniform1f(w.rims,t.style==="Voxels"?1:0),e.enable(e.CULL_FACE),g.drawArraysInstancedANGLE(e.TRIANGLE_STRIP,0,4,a.count),e.disable(e.CULL_FACE),e.disableVertexAttribArray(x.corner);else{let T=_(t);p(x.position,T.position,3,e.FLOAT,!1),p(x.color,T.colors,t.channels||3,e.UNSIGNED_BYTE,!0);let[C,k,U]=t.size||[14,1.5,4],F=n.pointScale||1;e.uniform4f(w.size,C*F,k*F,U*F,i);let E=Math.min(t.solid??t.count,t.count);e.uniform1f(w.soft,0),E&&e.drawArrays(e.POINTS,0,E),E<t.count&&(e.depthMask(!1),e.uniform1f(w.soft,1),e.drawArrays(e.POINTS,E,t.count-E),e.depthMask(!0))}return r.drawImage(o,0,0,n.width,n.height),a?{size:a.size}:!0}}var L;function V(o,e,b){return L===void 0&&(L=W()),L?L(o,e,b):!1}function H(o){if(o._points!==void 0)return o._points;o._points=null;let e=s=>o.fields?.find(d=>d.name===s),b=e("x"),f=e("y"),g=e("z"),u=e("rgb"),l=o.width*o.height,m=o.point_step;if(!b||!f||!g||!m||o.is_bigendian||o.data.length<l*m)return null;let y=new DataView(o.data.buffer,o.data.byteOffset,o.data.byteLength),_=[0,0];if(u)for(let s=0;s<l;++s)++_[y.getUint8(s*m+u.offset+3)?1:0];else _[0]=l;let h=_.map(s=>({xyz:new Float32Array(s*3),color:new Uint8Array(s*3),channels:3,count:0}));for(let s=0;s<l;++s){let d=s*m,P=h[u&&y.getUint8(d+u.offset+3)?1:0],{xyz:A,color:p}=P,r=P.count++*3;A[r]=y.getFloat32(d+b.offset,!0),A[r+1]=y.getFloat32(d+f.offset,!0),A[r+2]=y.getFloat32(d+g.offset,!0);let t=u?y.getUint32(d+u.offset,!0):11842740;p[r]=t>>16&255,p[r+1]=t>>8&255,p[r+2]=t&255}return o._points=h}export{B as PROJECT,H as decodeCloud,V as drawPoints,D as shaderProgram};
