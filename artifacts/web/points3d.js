var C=`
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
}`,N=`
attribute vec3 position;
attribute vec4 color;
uniform vec4 size;    // k min max · 화면 배율 (devicePixelRatio)
${C}
void main() {
  gl_Position = project(position);
  gl_PointSize = clamp(size.x / gl_Position.w, size.y, size.z) * size.w;
  tint = vec4(color.rgb * color.a, color.a);
}`,U="precision mediump float; varying vec4 tint; uniform float soft; void main() { gl_FragColor = tint * (soft > 0.5 ? clamp(1.0 - 2.0 * distance(gl_PointCoord, vec2(0.5)), 0.0, 1.0) : 1.0); }",M=`
attribute vec3 position;  // 칸
attribute vec4 color;     // r g b · 면 (0..5 = -x +x -y +y -z +z)
attribute vec2 corner;
uniform float box;
varying vec2 inside;      // 면 안의 자리 0..1
${C}
void main() {
  float side = floor(color.a * 255.0 + 0.5), axis = floor(side / 2.0), plus = side - axis * 2.0;
  vec2 q = plus > 0.5 ? corner : corner.yx;
  vec3 at = position + (axis < 0.5 ? vec3(plus, q) : axis < 1.5 ? vec3(q.y, plus, q.x) : vec3(q, plus));
  gl_Position = project(at * box);
  float shade = axis < 0.5 ? mix(0.80, 0.88, plus) : axis < 1.5 ? mix(0.72, 0.94, plus) : mix(0.60, 1.0, plus);  // 면마다 약한 음영 — src/core/point_boxes.cpp 와 같다
  tint = vec4(color.rgb * shade, 1.0);
  inside = corner;
}`,G=`#extension GL_OES_standard_derivatives : enable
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
}`,I=1e4;function D(o,e,d){let l=o.createProgram();for(let[s,u]of[[o.VERTEX_SHADER,e],[o.FRAGMENT_SHADER,d]]){let a=o.createShader(s);if(o.shaderSource(a,u),o.compileShader(a),!o.getShaderParameter(a,o.COMPILE_STATUS))throw new Error(o.getShaderInfoLog(a)??"");o.attachShader(l,a)}if(o.linkProgram(l),!o.getProgramParameter(l,o.LINK_STATUS))throw new Error(o.getProgramInfoLog(l)??"");return l}function W(){let o=document.createElement("canvas"),e=o.getContext("webgl",{alpha:!0,premultipliedAlpha:!0,antialias:!1,depth:!0});if(!e)return null;let d=!1;o.addEventListener("webglcontextlost",r=>{r.preventDefault(),d=!0});let l=(r,t)=>{let n=D(e,r,t),f={},c={};for(let m of["position","color","corner"])f[m]=e.getAttribLocation(n,m);for(let m of["frame","camera","lens","size","soft","box","rims"])c[m]=e.getUniformLocation(n,m);return{program:n,at:f,u:c}},s=e.getExtension("ANGLE_instanced_arrays");e.getExtension("OES_standard_derivatives");let u,a;try{u=l(N,U),s&&(a=l(M,G))}catch(r){return console.warn("3D points: no WebGL shader, drawing on the CPU",r),null}let x=(r,t)=>{e.bindBuffer(e.ARRAY_BUFFER,r),e.bufferData(e.ARRAY_BUFFER,t,e.STATIC_DRAW)},i=new Map,z=r=>{let t=i.get(r.key);return t||i.set(r.key,t={position:e.createBuffer(),colors:e.createBuffer()}),t.xyz===r.xyz&&t.color===r.color||(x(t.position,r.xyz),x(t.colors,r.color),t.xyz=r.xyz,t.color=r.color),t},y=new Map,b=e.createBuffer();x(b,new Float32Array([0,0,1,0,0,1,1,1]));let p=null,v=()=>{let r=new Worker(new URL("./point_boxes.js",import.meta.url),{type:"module"});return r.onerror=t=>console.warn("3D boxes: failed, drawing points",t.message),r.onmessage=({data:t})=>{let n=y.get(t.key);n&&(Object.assign(n,n.asked,{asked:null,size:t.boxes.size,count:t.boxes.count}),x(n.position,t.boxes.cell),x(n.colors,t.boxes.color))},r},h=(r,t)=>{let n=r.key+" "+(t??""),f=performance.now(),c=y.get(n);if(!c){for(let[R,w]of y)f-w.at>I&&(e.deleteBuffer(w.position),e.deleteBuffer(w.colors),y.delete(R));y.set(n,c={position:e.createBuffer(),colors:e.createBuffer(),at:f,count:0,asked:null})}c.at=f;let m=r.boxSize||0,A=r.minPoints||1;return!c.asked&&(c.xyz!==r.xyz||c.color!==r.color||c.boxSize!==m||c.minPoints!==A)&&(p??=v(),c.asked={xyz:r.xyz,color:r.color,boxSize:m,minPoints:A},p.postMessage({key:n,xyz:r.xyz,color:r.color,channels:r.channels||3,count:Math.min(r.solid??r.count,r.count),size:m,minPoints:A})),c.size?c:null},g=(r,t,n,f,c,m=0)=>{e.bindBuffer(e.ARRAY_BUFFER,t),e.enableVertexAttribArray(r),e.vertexAttribPointer(r,n,f,c,0,0),s?.vertexAttribDivisorANGLE(r,m)};return console.info("3D points: WebGL",e.getParameter(e.VERSION)),(r,t,n)=>{if(d||e.isContextLost())return!1;if(!t.count)return!0;let f=(t.style==="Boxes"||t.style==="Voxels")&&a?h(t,n.app):null,c=window.devicePixelRatio||1,m=Math.max(1,Math.floor(n.width*c)),A=Math.max(1,Math.floor(n.height*c));(o.width!==m||o.height!==A)&&(o.width=m,o.height=A),e.viewport(0,0,m,A),e.clearColor(0,0,0,0),e.clear(e.COLOR_BUFFER_BIT|e.DEPTH_BUFFER_BIT),e.enable(e.DEPTH_TEST),e.enable(e.BLEND),e.blendFunc(e.ONE,e.ONE_MINUS_SRC_ALPHA);let{program:R,at:w,u:_}=f?a:u;e.useProgram(R);let S=t.frame||{},P=n.camera;if(e.uniform4f(_.frame,S.x||0,S.y||0,S.yaw||0,(S.z||0)-(P.tz||0)),e.uniform4f(_.camera,P.tx,P.ty,P.yaw,P.pitch),e.uniform4f(_.lens,P.distance,Math.min(n.width,n.height)*.95,n.width,n.height),f)g(w.position,f.position,3,e.FLOAT,!1,1),g(w.color,f.colors,4,e.UNSIGNED_BYTE,!0,1),g(w.corner,b,2,e.FLOAT,!1),e.uniform1f(_.box,f.size),e.uniform1f(_.rims,t.style==="Voxels"?1:0),e.enable(e.CULL_FACE),s.drawArraysInstancedANGLE(e.TRIANGLE_STRIP,0,4,f.count),e.disable(e.CULL_FACE),e.disableVertexAttribArray(w.corner);else{let T=z(t);g(w.position,T.position,3,e.FLOAT,!1),g(w.color,T.colors,t.channels||3,e.UNSIGNED_BYTE,!0);let[B,k,O]=t.size||[14,1.5,4],L=n.pointScale||1;e.uniform4f(_.size,B*L,k*L,O*L,c);let E=Math.min(t.solid??t.count,t.count);e.uniform1f(_.soft,0),E&&e.drawArrays(e.POINTS,0,E),E<t.count&&(e.depthMask(!1),e.uniform1f(_.soft,1),e.drawArrays(e.POINTS,E,t.count-E),e.depthMask(!0))}return r.drawImage(o,0,0,n.width,n.height),f?{size:f.size}:!0}}var F;function q(o,e,d){return F===void 0&&(F=W()),F?F(o,e,d):!1}function V({fields:o,data:e,width:d,height:l,point_step:s,is_bigendian:u}){let a=r=>o?.find(t=>t.name===r)?.offset,x=a("x"),i=a("y"),z=a("z"),y=a("rgb"),b=d*l,p=y!==void 0;if(x===void 0||i===void 0||z===void 0||!s||u||e.length<b*s)return null;if(p&&[x,i,z,y,s].every(r=>r%4===0)){let{buffer:r,byteOffset:t}=e.byteOffset%4?e.slice(0,b*s):e,n=b*s/4;return{count:b,colored:p,floats:new Float32Array(r,t,n),words:new Uint32Array(r,t,n),step:s/4,x:x/4,y:i/4,z:z/4,rgb:y/4}}let v=new DataView(e.buffer,e.byteOffset,e.byteLength),h=new Float32Array(b*4),g=new Uint32Array(h.buffer);for(let r=0,t=0,n=0;r<b;++r,t+=s,n+=4)h[n]=v.getFloat32(t+x,!0),h[n+1]=v.getFloat32(t+i,!0),h[n+2]=v.getFloat32(t+z,!0),g[n+3]=p?v.getUint32(t+y,!0):11842740;return{count:b,colored:p,floats:h,words:g,step:4,x:0,y:1,z:2,rgb:3}}function H(o){if(o._points!==void 0)return o._points;o._points=null;let e=V(o);if(!e)return null;let{floats:d,words:l,step:s}=e,u=e.count*s,a=0;for(let i=e.rgb;i<u;i+=s)l[i]>>>24&&++a;let x=[e.count-a,a].map(i=>({xyz:new Float32Array(i*3),color:new Uint8Array(i*3),channels:3,count:0}));for(let i=0;i<u;i+=s){let z=d[i+e.x],y=d[i+e.y],b=d[i+e.z],p=l[i+e.rgb];if(!Number.isFinite(z+y+b))continue;let v=x[p>>>24?1:0],{xyz:h,color:g}=v,r=v.count++*3;h[r]=z,h[r+1]=y,h[r+2]=b,g[r]=p>>16,g[r+1]=p>>8,g[r+2]=p}for(let i of x)i.count*3<i.xyz.length&&(i.xyz=i.xyz.slice(0,i.count*3),i.color=i.color.slice(0,i.count*3));return o._points=x}function X(o,e,d,l){let s=JSON.stringify(l);for(let[u,a]of(H(d)??[]).entries())a.count&&(a._placed?.pose!==s&&(a._placed={pose:s,xyz:j(a.xyz,l)}),o.drawPoints({...a,key:u?e+" marked":e,xyz:a._placed.xyz}))}function j(o,{r:e,t:d}){let l=new Float32Array(o.length);for(let s=0;s<o.length;s+=3)for(let u=0;u<3;++u)l[s+u]=e[u*3]*o[s]+e[u*3+1]*o[s+1]+e[u*3+2]*o[s+2]+d[u];return l}export{C as PROJECT,V as cloudReader,H as decodeCloud,X as drawCloudAt,q as drawPoints,D as shaderProgram};
