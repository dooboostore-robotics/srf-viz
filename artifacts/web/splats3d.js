var M=n=>3*((n+1)**2-1),z=n=>4*Math.ceil((7+Math.ceil(M(n)/4))/4),I=(n,a,e)=>n>a?n<e?n:e:a,S=n=>Math.round(I(n,0,1)*1023);function F({degree:n,positions:a,scales:e,rotations:h,opacities:g,harmonics:x}){let r=g.length,m=M(n),c=m+3,f=z(n),d=new Uint32Array(r*f),y=new Float32Array(d.buffer),u=new Uint8Array(d.buffer);if(a.length!==r*3||e.length!==r*3||h.length!==r*4||x.length!==r*c)throw new Error("splats: the array lengths do not match");let p=-8,t=1e-6;for(let i of e)i>p&&i<20&&(p=i);for(let i=0;i<x.length;++i)i%c>2&&Math.abs(x[i])>t&&(t=Math.min(Math.abs(x[i]),8));for(let i=0;i<r;++i){let A=i*f,R=i*c,E=l=>S((e[i*3+l]- -9)/(p- -9)),o=l=>S((.5+.28209479177387814*x[R+l]- -1)/4);for(let l=0;l<3;++l)y[A+l]=a[i*3+l];let s=[0,1,2,3].map(l=>h[i*4+l]),b=s.reduce((l,T,_)=>Math.abs(T)>Math.abs(s[l])?_:l,0),v=(Math.hypot(...s)||1)*(s[b]<0?-1:1),w=[0,1,2,3].filter(l=>l!==b).map(l=>S(s[l]/v*Math.SQRT1_2+.5));d[A+3]=w[0]|w[1]<<10|w[2]<<20|b<<30,d[A+4]=E(0)|E(1)<<10|E(2)<<20,d[A+5]=o(0)|o(1)<<10|o(2)<<20,d[A+6]=Math.round(255/(1+Math.exp(-g[i])));for(let l=0;l<m;++l)u[(A+7)*4+l]=Math.round((I(x[R+3+l]/t,-1,1)+1)*127)}return{count:r,degree:n,words:d,scaleHigh:p,restMost:t}}function L(n,[a,e,h,g],x){let r=n.length/3,m=new Float32Array(r),c=65536,f=1/0,d=-1/0,y=0;for(let t=0;t<r;++t){let i=m[t]=a*n[t*3]+e*n[t*3+1]+h*n[t*3+2]+g;i>.1&&i<1e6&&(m[t]<f&&(f=m[t]),m[t]>d&&(d=m[t]))}let u=new Uint32Array(c+1),p=(c-1)/Math.max(d-f,1e-6);for(let t=0;t<r;++t)m[t]>=f&&m[t]<=d&&(++u[1+((d-m[t])*p|0)],++y);for(let t=0;t<c;++t)u[t+1]+=u[t];for(let t=0;t<r;++t)m[t]>=f&&m[t]<=d&&(x[u[(d-m[t])*p|0]++]=t);return y}var D=`#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;
uniform usampler2D splats;
uniform mat3 turn;      // 카메라 <- map
uniform vec3 move, eye;
uniform vec4 lens;      // fx fy cx cy
uniform vec4 coding;    // 로그 크기의 끝 · 색 나머지의 끝 · 스플랫마다 texel · 색 나머지 계수의 수
uniform vec2 size;
in uint which;
in vec2 corner;         // ±3 시그마
out vec2 inside;
out vec4 tint;
uvec4 texel(int k) { int i = int(which) * int(coding.z) + k; return texelFetch(splats, ivec2(i % 2048, i / 2048), 0); }
vec3 ten(uint v) { return vec3(v & 1023u, v >> 10 & 1023u, v >> 20 & 1023u) / 1023.0; }
void main() {
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // 안 그린다
  inside = vec2(0.0);
  tint = vec4(0.0);
  uvec4 first = texel(0), second = texel(1);
  vec3 p = uintBitsToFloat(first.xyz), y = turn * p + move;
  if (!(y.z > 0.1)) return;
  vec3 s = exp(-9.0 + ten(second.x) * (coding.x - (-9.0))), r = (ten(first.w) - 0.5) * 1.4142135624;
  float big = sqrt(max(0.0, 1.0 - dot(r, r)));
  uint at = first.w >> 30;
  vec4 q = at == 0u ? vec4(big, r) : at == 1u ? vec4(r.x, big, r.yz) : at == 2u ? vec4(r.xy, big, r.z) : vec4(r, big);  // w x y z
  mat3 a = turn * mat3(
    1.0 - 2.0 * (q.z * q.z + q.w * q.w), 2.0 * (q.y * q.z + q.w * q.x), 2.0 * (q.y * q.w - q.z * q.x),
    2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.y * q.y + q.w * q.w), 2.0 * (q.z * q.w + q.y * q.x),
    2.0 * (q.y * q.w + q.z * q.x), 2.0 * (q.z * q.w - q.y * q.x), 1.0 - 2.0 * (q.y * q.y + q.z * q.z));
  a = mat3(a[0] * s.x, a[1] * s.y, a[2] * s.z);
  // 화면의 Σ' = m mᵀ + 0.3. 가운데가 화면 밖인 가까운 스플랫은 1 차 근사가 깨져 화면을 덮는다: 기울기를 가장자리의 값으로 묶는다
  vec2 most = 1.1 * lens.zw / lens.xy, slope = clamp(y.xy / y.z, -most, most);
  vec3 m0 = lens.x / y.z * (vec3(a[0].x, a[1].x, a[2].x) - slope.x * vec3(a[0].z, a[1].z, a[2].z));
  vec3 m1 = lens.y / y.z * (vec3(a[0].y, a[1].y, a[2].y) - slope.y * vec3(a[0].z, a[1].z, a[2].z));
  float s00 = dot(m0, m0) + 0.3, s01 = dot(m0, m1), s11 = dot(m1, m1) + 0.3;
  vec3 c = cross(m0, m1);
  float det = dot(c, c) + 0.3 * (s00 + s11) - 0.09;  // 빼지 않는 꼴: 길쭉한 것이 음수가 되지 않는다
  if (!(det < 1e30)) return;
  vec2 center = lens.xy * y.xy / y.z + lens.zw;
  if (any(greaterThan(abs(center - size * 0.5), size * 0.5 + 3.0 * sqrt(vec2(s00, s11))))) return;
  float wide = (s00 + s11) * 0.5 + length(vec2((s00 - s11) * 0.5, s01)), angle = abs(s01) + abs(s00 - s11) < 1e-9 ? 0.0 : 0.5 * atan(2.0 * s01, s00 - s11);
  vec2 along = vec2(cos(angle), sin(angle)), pixel = center + corner.x * sqrt(wide) * along + corner.y * sqrt(det / wide) * vec2(-along.y, along.x);
  gl_Position = vec4((pixel + 0.5) / size * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
  inside = corner;
  // 색: 기본 + 보는 방향의 구면 조화
  vec3 rgb = -1.0 + 4.0 * ten(second.y), d = normalize(p - eye);
  int rest = int(coding.w), used = rest / 3;
  if (used > 0) {
    float b[15];
    b[0] = -0.4886025119 * d.y; b[1] = 0.4886025119 * d.z; b[2] = -0.4886025119 * d.x;
    if (used > 3) {
      b[3] = 1.0925484306 * d.x * d.y; b[4] = -1.0925484306 * d.y * d.z; b[5] = 0.3153915653 * (3.0 * d.z * d.z - 1.0);
      b[6] = -1.0925484306 * d.x * d.z; b[7] = 0.5462742153 * (d.x * d.x - d.y * d.y);
    }
    if (used > 8) {
      b[8] = -0.5900435899 * d.y * (3.0 * d.x * d.x - d.y * d.y); b[9] = 2.8906114426 * d.x * d.y * d.z; b[10] = -0.4570457995 * d.y * (5.0 * d.z * d.z - 1.0);
      b[11] = 0.3731763326 * d.z * (5.0 * d.z * d.z - 3.0); b[12] = -0.4570457995 * d.x * (5.0 * d.z * d.z - 1.0); b[13] = 1.4453057213 * d.z * (d.x * d.x - d.y * d.y);
      b[14] = -0.5900435899 * d.x * (d.x * d.x - 3.0 * d.y * d.y);
    }
    uvec4 have = second;
    int loaded = 1;
    for (int k = 0; k < rest; ++k) {
      int word = 7 + k / 4;
      if (word / 4 != loaded) { loaded = word / 4; have = texel(loaded); }
      rgb[k / used] += b[k % used] * coding.y * (float(have[word % 4] >> (8 * (k % 4)) & 255u) / 127.0 - 1.0);
    }
  }
  tint = vec4(max(rgb, 0.0), float(second.z & 255u) / 255.0);
}`,O=`#version 300 es
precision highp float;
in vec2 inside;
in vec4 tint;
out vec4 color;
void main() {
  float far = dot(inside, inside);
  if (far > 9.0) discard;
  float alpha = tint.a * exp(-0.5 * far);
  color = vec4(tint.rgb * alpha, alpha);
}`;function C(n,a){let e=n.getContext("webgl2",{antialias:!1,depth:!1,preserveDrawingBuffer:!0,powerPreference:"high-performance"});if(!e)return null;let h,g,x=null,r=null,m,c=null,f=0,d="",y=null,u=!1,p=null,t=0,i=()=>{h=e.createProgram();for(let[b,v]of[[e.VERTEX_SHADER,D],[e.FRAGMENT_SHADER,O]]){let w=e.createShader(b);if(e.shaderSource(w,v),e.compileShader(w),!e.getShaderParameter(w,e.COMPILE_STATUS)&&!e.isContextLost())throw new Error(e.getShaderInfoLog(w)??"");e.attachShader(h,w)}if(e.linkProgram(h),!e.getProgramParameter(h,e.LINK_STATUS)&&!e.isContextLost())throw new Error(e.getProgramInfoLog(h)??"");g=Object.fromEntries(["turn","move","eye","lens","coding","size"].map(b=>[b,e.getUniformLocation(h,b)]));let o=e.getAttribLocation(h,"which"),s=e.getAttribLocation(h,"corner");e.bindVertexArray(e.createVertexArray()),e.bindBuffer(e.ARRAY_BUFFER,e.createBuffer()),e.bufferData(e.ARRAY_BUFFER,new Float32Array([-3,-3,3,-3,-3,3,3,3]),e.STATIC_DRAW),e.enableVertexAttribArray(s),e.vertexAttribPointer(s,2,e.FLOAT,!1,0,0),e.bindBuffer(e.ARRAY_BUFFER,e.createBuffer()),e.enableVertexAttribArray(o),e.vertexAttribIPointer(o,1,e.UNSIGNED_INT,0,0),e.vertexAttribDivisor(o,1),e.useProgram(h),e.enable(e.BLEND),e.blendFunc(e.ONE,e.ONE_MINUS_SRC_ALPHA),e.clearColor(0,0,0,0)},A=o=>{let s=o.words.length/4,b=Math.max(1,Math.ceil(s/2048)),v=Math.floor(s/2048),w=s-v*2048;if(b>e.getParameter(e.MAX_TEXTURE_SIZE))throw new Error("too many splats: "+o.count);e.deleteTexture(x),e.bindTexture(e.TEXTURE_2D,x=e.createTexture());for(let l of[e.TEXTURE_MIN_FILTER,e.TEXTURE_MAG_FILTER])e.texParameteri(e.TEXTURE_2D,l,e.NEAREST);e.texStorage2D(e.TEXTURE_2D,1,e.RGBA32UI,2048,b),v&&e.texSubImage2D(e.TEXTURE_2D,0,0,0,2048,v,e.RGBA_INTEGER,e.UNSIGNED_INT,o.words),w&&e.texSubImage2D(e.TEXTURE_2D,0,0,v,w,1,e.RGBA_INTEGER,e.UNSIGNED_INT,o.words,v*2048*4),e.bufferData(e.ARRAY_BUFFER,o.count*4,e.DYNAMIC_DRAW),f=0,d=""};i(),n.addEventListener("webglcontextlost",o=>o.preventDefault()),n.addEventListener("webglcontextrestored",()=>{i(),r&&A(r),a()});let R=({room:o,used:s,ms:b})=>{u=!1,p=o,t=b,e.isContextLost()||(e.bufferSubData(e.ARRAY_BUFFER,0,o,0,s),f=s),a(),E()},E=()=>{if(u||!y||!r)return;let o=y,s=p??new Uint32Array(r.count);if(y=p=null,u=!0,c)return c.postMessage({row:o,room:s},[s.buffer]);let b=performance.now(),v=L(m,o,s),w=performance.now()-b;queueMicrotask(()=>R({room:s,used:v,ms:w}))};return{set(o){c?.terminate(),c=p=y=null,u=!1,r=o;let s=z(r.degree),b=new Float32Array(r.words.buffer,r.words.byteOffset,r.words.length);m=new Float32Array(r.count*3);for(let v=0;v<r.count;++v)for(let w=0;w<3;++w)m[v*3+w]=b[v*s+w];A(r);try{let v="const sort="+L+";let xyz;onmessage=({data})=>{if(data.xyz){xyz=data.xyz;return;}const from=performance.now(),used=sort(xyz,data.row,data.room);postMessage({room:data.room,used,ms:performance.now()-from},[data.room.buffer]);};",w=URL.createObjectURL(new Blob([v],{type:"text/javascript"})),l=new Worker(w);l.onmessage=T=>{c===l&&R(T.data)},l.onerror=()=>{c===l&&(c=null,u=!1,d="",a())},l.postMessage({xyz:m}),c=l}catch{c=null}},draw({rotation:o,translation:s,fx:b,fy:v,cx:w,cy:l}){if(!r||e.isContextLost())return!1;let T=[o[6],o[7],o[8],s[2]];return T.join()!==d&&(d=T.join(),y=T,E()),e.viewport(0,0,n.width,n.height),e.clear(e.COLOR_BUFFER_BIT),e.uniformMatrix3fv(g.turn,!0,o),e.uniform3f(g.move,s[0],s[1],s[2]),e.uniform3fv(g.eye,[0,1,2].map(_=>-(o[_]*s[0]+o[3+_]*s[1]+o[6+_]*s[2]))),e.uniform4f(g.lens,b,v,w,l),e.uniform4f(g.coding,r.scaleHigh,r.restMost,z(r.degree)/4,M(r.degree)),e.uniform2f(g.size,n.width,n.height),e.drawArraysInstanced(e.TRIANGLE_STRIP,0,4,f),!u&&!y},free(){c?.terminate(),c=r=null,e.getExtension("WEBGL_lose_context")?.loseContext()},get stats(){return{count:r?.count??0,shown:f,sortMs:t,worker:!!c}}}}function U(n){let{fields:a,point_step:e}=n,h=n.width*n.height,g=h*e;if(n.is_bigendian||n.data.length<g)throw new Error("splats: unexpected layout");let x=u=>{let p=a.find(t=>t.name===u&&t.datatype===7);if(!p)throw new Error("splats: missing field "+u);return p.offset},r=a.filter(u=>u.name.startsWith("f_rest_")).length,m=Math.sqrt(r/3+1)-1;if(![0,1,2,3].includes(m))throw new Error("splats: unexpected number of color coefficients: "+r);let c=(u,p)=>Array.from({length:p},(t,i)=>x(u+i)),f={positions:["x","y","z"].map(x),scales:c("scale_",3),rotations:c("rot_",4),opacities:[x("opacity")],harmonics:[...c("f_dc_",3),...c("f_rest_",r)]},d=new DataView(n.data.buffer,n.data.byteOffset,n.data.byteLength),y=u=>{let p=new Float32Array(h*u.length),t=0;for(let i=0;i<g;i+=e)for(let A of u)p[t++]=d.getFloat32(i+A,!0);return p};return{degree:m,positions:y(f.positions),scales:y(f.scales),rotations:y(f.rotations),opacities:y(f.opacities),harmonics:y(f.harmonics)}}var q=class{constructor(){this.view=null;this.canvas=null;this.coming=null;this.count=0;this.drawn="";this.pose="";this.frame="";this.failed=!1;this.empty=!1;this.wrong=""}clear(){this.view?.free(),Object.assign(this,{view:null,canvas:null,coming:null,count:0,drawn:"",pose:"",frame:"",failed:!1,empty:!1,wrong:""})}apply(a){if(!(a.width*a.height)){this.clear(),this.empty=!0;return}Object.assign(this,{coming:a,empty:!1,wrong:""})}ready(){if(this.coming&&!this.failed){let a=this.coming;if(this.coming=null,this.canvas??=document.createElement("canvas"),this.view??=C(this.canvas,()=>{this.drawn=""}),!this.view)return!(this.failed=!0);this.view.set(F(U(a))),this.count=this.view.stats.count,this.frame=a.header.frame,this.drawn=""}return this.count>0}};function P({yaw:n,pitch:a,distance:e,tx:h,ty:g,tz:x=0},r,m,c,f={}){let d=Math.cos(n),y=Math.sin(n),u=Math.cos(a),p=Math.sin(a),t=Math.cos(f.yaw||0),i=Math.sin(f.yaw||0),A=Math.min(r,m)*.95*c,R=[[d,y,0],[y*u,-d*u,-p],[-y*p,d*p,-u]],E=[(f.x||0)-h,(f.y||0)-g,(f.z||0)-x];return{rotation:R.flatMap(([o,s,b])=>[o*t+s*i,s*t-o*i,b]),translation:R.map((o,s)=>o[0]*E[0]+o[1]*E[1]+o[2]*E[2]+(s===2?e:0)),fx:A,fy:A,cx:r*c/2-.5,cy:m*c*.56-.5}}function N(n,a,{camera:e,width:h,height:g},{frame:x}={}){if(!a.canvas||!a.view)return;let r=JSON.stringify([e.yaw,e.pitch,e.distance,e.tx,e.ty,e.tz,h,g,x]),m=r===a.pose;a.pose=r;let c=window.devicePixelRatio||1,f=m?c:Math.min(c,1),d=r+f;if(d!==a.drawn){let y=Math.max(1,Math.floor(h*f)),u=Math.max(1,Math.floor(g*f));(a.canvas.width!==y||a.canvas.height!==u)&&Object.assign(a.canvas,{width:y,height:u}),a.drawn=d,a.view.draw(P(e,h,g,f,x))}n.drawImage(a.canvas,0,0,h,g)}export{q as SplatCloud,U as decodeSplats,N as drawSplats,P as orbitPose,F as packSplats,M as restOf,L as sortSplats,C as splatView,z as strideOf};
