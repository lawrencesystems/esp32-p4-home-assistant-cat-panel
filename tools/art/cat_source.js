/* Cat sprites. Every pose is drawn facing RIGHT with (0,0) at the feet. */
const CAT = (() => {
  const B='#4a3331', O='#e98a35', C='#f4c78f', M='#ffedd3', K='#1f1112', P='#f79aa8', TAU=Math.PI*2;
  const line=(g,a)=>{g.beginPath();g.moveTo(a[0],a[1]);a.length>4?g.quadraticCurveTo(a[2],a[3],a[4],a[5]):g.lineTo(a[2],a[3]);g.stroke()};
  const ell=(g,e)=>{g.beginPath();g.ellipse(e[0],e[1],e[2],e[3],e[4]||0,0,TAU)};
  // a group shares one outline: dark pass first, then the fills
  function group(g,items){
    g.lineCap=g.lineJoin='round';
    for(const pass of [0,1]) for(const i of items){
      if(i.l){g.strokeStyle=pass?(i.c||B):K;g.lineWidth=i.w+(pass?0:5);line(g,i.l)}
      else if(i.t){g.beginPath();i.t.forEach((p,n)=>n?g.lineTo(p[0],p[1]):g.moveTo(p[0],p[1]));g.closePath();
        if(pass){g.fillStyle=i.c||B;g.fill()}else{g.strokeStyle=g.fillStyle=K;g.lineWidth=5;g.stroke();g.fill()}}
      else {ell(g,i.e);if(pass){g.fillStyle=i.c||B;g.fill()}else{g.strokeStyle=g.fillStyle=K;g.lineWidth=5;g.stroke();g.fill()}}
    }
  }
  const dot=(g,e,c)=>{ell(g,e);g.fillStyle=c;g.fill()};
  const mark=(g,a,w,c)=>{g.lineCap='round';g.strokeStyle=c;g.lineWidth=w;line(g,a)};
  // tortoiseshell patches: [t along spine, offset across, rx, ry, color]
  const COAT=[[.02,-8,9,8,O],[.3,5,10,8,O],[.42,-11,8,6,C],[.66,-6,9,9,O],[.95,8,9,8,O],[.8,12,6,5,C]];
  const tuft=(x,y,dx,dy,w,c)=>({t:[[x-dy*w,y+dx*w],[x+dx,y+dy],[x+dy*w,y-dx*w]],c});
  const fur=(g,x,y,dx,dy,c)=>mark(g,[x,y,x+dx,y+dy],1.8,c);
  const group2=(g,e,ux,uy)=>{g.fillStyle=C;g.beginPath();g.moveTo(e[0]-uy*5,e[1]+ux*5);g.lineTo(e[0]+ux*12,e[1]+uy*12);g.lineTo(e[0]+uy*5,e[1]-ux*5);g.closePath();g.fill()};
  function plume(g,l){ // fluffy tail
    const q=t=>{const u=1-t;return l.length>4?[u*u*l[0]+2*u*t*l[2]+t*t*l[4],u*u*l[1]+2*u*t*l[3]+t*t*l[5]]:[lerp(l[0],l[2],t),lerp(l[1],l[3],t)]},lerp=(a,b,t)=>a+(b-a)*t;
    const it=[];for(const [t,r]of[[0,6],[.2,8],[.4,10],[.6,11.5],[.8,11],[.97,8]]){const p=q(t);it.push({e:[p[0],p[1],r,r]})}
    const e=q(1),d=q(.85),n=Math.hypot(e[0]-d[0],e[1]-d[1])||1,ux=(e[0]-d[0])/n,uy=(e[1]-d[1])/n;
    it.push(tuft(e[0],e[1],ux*14,uy*14,.45));
    const m=q(.62);it.push(tuft(m[0],m[1],-uy*17+ux*7,ux*17+uy*7,.35),tuft(m[0],m[1],uy*17+ux*7,-ux*17+uy*7,.35));
    group(g,it);const o=q(.55),c=q(.9),z=q(.25);const A=Math.atan2(uy,ux);dot(g,[o[0]-uy*3,o[1]+ux*3,12,6.5,A],O);dot(g,[z[0],z[1],6,3.4,A],O);g.fillStyle=O;g.beginPath();g.ellipse(c[0],c[1],8,8,0,0,TAU);g.fill();group2(g,e,ux,uy);
  }
  function head(g,x,y,o={}){
    const s=(o.look||0)*7, b=(o.ears||0)*5;
    g.save();g.translate(x,y);g.rotate(o.tilt||0);
    group(g,[{t:[[-28,-9],[-26-b,-28+b],[-12,-21]]},{t:[[28,-9],[26-b,-28+b],[12,-21]],c:O},
      tuft(-25,6,-13,5,.5),tuft(-21,14,-10,9,.5),tuft(25,6,13,5,.5,O),tuft(21,14,10,9,.5,C),tuft(-8,19,-3,9,.7),tuft(8,19,3,9,.7,C),{e:[0,0,31,23]}]);
    // patched face, clipped to the skull
    g.save();ell(g,[0,0,31,23]);g.clip();
    if(o.back){dot(g,[14,-10,13,10],O);dot(g,[-24,12,14,9],O);dot(g,[4,-20,5,9],C)}
    else{dot(g,[21+s*.6,-5,20,19],O);dot(g,[-24+s*.4,13,11,8],O);dot(g,[s*.8+1,-19,5,9],C);dot(g,[25,14,12,8],C);dot(g,[-15+s*.5,-19,6,4],O)}
    g.restore();
    if(o.back){for(const k of[-9,0,9])fur(g,k,9-Math.abs(k)*.3,0,6,K);g.restore();return}
    g.fillStyle=P;for(const k of[-1,1]){g.beginPath();g.moveTo(k*24.5,-13);g.lineTo(k*24.5-b,-23+b);g.lineTo(k*17,-19);g.closePath();g.fill()}
    dot(g,[s-6.5,9.5,8.5,6.6],C);dot(g,[s+6.5,9.5,8.5,6.6],M);dot(g,[s,13.5,6,4.4],M);
    const e=o.eyes||'open';
    for(const k of[-1,1]){const X=s+k*14;
      if(e=='closed'){g.strokeStyle=k<0?M:K;g.lineWidth=2.6;g.beginPath();g.arc(X,-4,6,Math.PI*.1,Math.PI*.9);g.stroke();mark(g,[X+k*5.5,-2,X+k*9,-1],2,k<0?M:K)}
      else{const r=e=='wide'?8.6:7.8;dot(g,[X,-2,r+1.8,r+1.8],K);dot(g,[X,-2,r,r],'#ffb52e');dot(g,[X+s*.12,-2,r*(e=='wide'?.68:.52),r*.8],K);dot(g,[X+2.4,-5,2.3,2.3],'#fff');dot(g,[X-2,1,1.1,1.1],'#fff');
        if(e!='wide'){g.save();ell(g,[X,-2,r+1.8,r+1.8]);g.clip();g.fillStyle=k<0?B:O;g.save();g.translate(X,-9);g.rotate(k*-.16);g.fillRect(-14,-6,28,7);g.fillStyle=K;g.fillRect(-14,1,28,2);g.restore();g.restore()}}}
    g.fillStyle='#e8657d';g.beginPath();g.moveTo(s-4,2.5);g.lineTo(s+4,2.5);g.lineTo(s,6.6);g.closePath();g.fill();
    g.strokeStyle=K;g.lineWidth=1.8;g.beginPath();g.moveTo(s,6.5);g.lineTo(s,9.5);g.stroke();g.beginPath();g.arc(s-3.4,12.4,3.4,Math.PI*1.12,Math.PI*1.95);g.stroke();g.beginPath();g.arc(s+3.4,12.4,3.4,Math.PI*1.05,Math.PI*1.88);g.stroke();
    if(o.yawn){const w=4+o.yawn*4,h=2+o.yawn*8.5;dot(g,[s,11+h*.6,w+1.6,h+1.6],K);dot(g,[s,11+h*.6,w,h],'#7a2436');dot(g,[s,11+h*1.05,w*.66,h*.45],P)}
    for(const k of[-1,1])for(const j of[0,1])mark(g,[s+k*14,9+j*3.5,s+k*34,8+j*7],1.4,'#fff');
    g.restore();
  }
  // side view body. p: hip, sh, arch, tail, legs [far hind, far front, near hind, near front], h
  function side(g,p){
    const [hx,hy]=p.hip,[sx,sy]=p.sh,mx=(hx+sx)/2,my=(hy+sy)/2-(p.arch||0),a=Math.atan2(sy-hy,sx-hx),ca=Math.cos(a),sa=Math.sin(a);
    const at=(t,o)=>{const q=1-t;return[q*q*hx+2*q*t*mx+t*t*sx-sa*o,q*q*hy+2*q*t*my+t*t*sy+ca*o]};
    plume(g,p.tail);
    group(g,p.legs.slice(0,2).map(l=>({l,w:12,c:'#33201f'})));
    group(g,[{l:[hx,hy,mx,my,sx,sy],w:39},...p.legs.slice(2).map((l,i)=>({l,w:14,c:i?O:B})),
      ...[-.1,.18,.45,.72,1].map((t,i)=>tuft(...at(t,15),-sa*11-ca*4,ca*11-sa*4,.55,i%2?O:B)),tuft(...at(-.1,0),-ca*24,-sa*24+4,.4)]);
    for(const [t,o,rx,ry,c]of COAT){const q=at(t,o);dot(g,[q[0],q[1],rx,ry,a],c)}
    for(const [t,o]of[[.15,3],[.5,-3],[.55,9],[.8,2]]){const q=at(t,o);fur(g,q[0],q[1],-ca*5-sa*3,-sa*5+ca*3,K)}
    p.legs.slice(2).forEach((l,i)=>{const n=l.length;dot(g,[l[n-2]+1,l[n-1]+.6,7,5],i?M:C)});
    const r=at(1.05,8);group(g,[tuft(r[0]-6,r[1]+2,-2,14,.5,C),tuft(r[0]+4,r[1]+2,3,14,.5,M),{e:[r[0],r[1]-2,12,10],c:M}]);
    head(g,...p.h);
  }
  function sit(g,f,n,o={}){
    const a=f/n*TAU,w=Math.sin(a)*7;
    plume(g,[16,-9,46,2,43+w,-28+Math.abs(w)*.4]);
    group(g,[{e:[0,-25,26,24]},{e:[-19,-10,13,10]},{e:[19,-10,13,10],c:O},tuft(-22,-24,-10,7,.6),tuft(22,-24,10,7,.6,O),tuft(-26,-9,-8,5,.6),tuft(26,-9,8,5,.6,O)]);
    dot(g,[17,-27,8,10],O);dot(g,[-18,-22,6,7],O);dot(g,[-20,-9,6,5],C);
    if(!o.groom)group(g,[{l:[-8,-18,-8,-5],w:13},{l:[8,-18,8,-5],w:13,c:O}]);else group(g,[{l:[-8,-18,-8,-5],w:13}]);
    dot(g,[-8,-4,7,5],C);if(!o.groom)dot(g,[8,-4,7,5],M);
    // ruff
    group(g,[tuft(-12,-28,-5,12,.6,C),tuft(-4,-26,-2,15,.6,M),tuft(5,-26,2,15,.6,M),tuft(13,-28,5,12,.6,C),{e:[0,-34,20,12],c:M}]);
    fur(g,-8,-30,-1,6,'#d9a878');fur(g,1,-29,0,7,'#d9a878');fur(g,9,-30,1,6,'#d9a878');
    if(o.groom){head(g,2,-60+Math.sin(a),{eyes:'closed',tilt:.16});const y=-45+Math.sin(a)*5;group(g,[{l:[10,-24,28,-30,14,y],w:13,c:O}]);dot(g,[13,y-1,7,6],M)}
    else head(g,0,-60+Math.sin(a)*.8,{eyes:o.shut||f==n-2?'closed':(o.eyes||'open'),look:o.look?Math.sin(a)*o.look:0,tilt:o.sway?Math.sin(a)*o.sway:0,yawn:o.yawn||0});
  }
  const S=Math.sin,A=Math.abs;
  const poses={
    walk:{n:8,fps:12,d(g,f){const a=f/8*TAU,ft=(b,q)=>[b+Math.cos(a+q)*12,-5-Math.max(0,-S(a+q))*8],b=S(a*2)*1.4;
      side(g,{hip:[-22,-31+b],sh:[14,-32-b],arch:0,tail:[-36,-32,-54,-40,-48+S(a)*4,-66],
        legs:[[-20,-24,...ft(-18,Math.PI)],[12,-24,...ft(16,Math.PI*1.5)],[-24,-24,...ft(-26,0)],[14,-24,...ft(12,Math.PI/2)]],h:[31,-50+b,{look:.8}]})}},
    run:{n:6,fps:16,d(g,f){const a=f/6*TAU,s=S(a),h=-A(s)*6;
      side(g,{hip:[-20-5*s,-30+h],sh:[14+7*s,-31+h],arch:s<0?9:-2,tail:[-34-5*s,-32+h,-52,-34+h,-66-3*s,-42+h+4*s],
        legs:[[-20-5*s,-24+h,-14-24*s,-6+h*1.1],[14+7*s,-24+h,20+22*s,-6+h*1.2],[-22-5*s,-24+h,-20-24*s,-5+h],[12+7*s,-24+h,12+24*s,-5+h*1.4]],h:[32+7*s,-46+h,{look:.9,ears:.8,eyes:'wide'}]})}},
    sit:{n:10,fps:7,d(g,f){sit(g,f,10)}},
    look:{n:10,fps:7,d(g,f){sit(g,f,10,{look:1,eyes:'wide'})}},
    groom:{n:6,fps:9,d(g,f){sit(g,f,6,{groom:1})}},
    // added for the wall panel: being petted, and a yawn
    purr:{n:8,fps:7,d(g,f){sit(g,f,8,{shut:1,sway:.13})}},
    yawn:{n:8,fps:5,d(g,f){const y=[0,.35,.8,1,1,1,.6,.15][f];sit(g,f,40,{shut:y>.3,yawn:y})}},
    bat:{n:6,fps:12,d(g,f){const e=[0,.35,1,1,.6,.2][f],u=[0,1,.7,.1,.2,.1][f];
      side(g,{hip:[-14,-17],sh:[4,-34],arch:0,tail:[-26,-10,-48,-2,-52,-20-S(f)*5],
        legs:[[-14,-12,-2,-5],[4,-28,8,-5],[-16,-12,-12,-5],[8,-32,18+e*8,-34-u*10,16+e*30,-14-u*34]],h:[16+e*3,-57,{look:.9,eyes:'wide'}]})}},
    crouch:{n:4,fps:10,d(g,f){const w=[0,2.5,0,-2.5][f];
      side(g,{hip:[-22+w,-27],sh:[12,-19],arch:0,tail:[-36+w,-28,-52,-34,-50-w*3,-58],
        legs:[[-20,-18,-14,-5],[12,-16,24,-5],[-24+w,-20,-26,-5],[12,-16,18,-5]],h:[30,-27,{look:.7,eyes:'wide',ears:.3}]})}},
    jump:{n:2,fps:3,d(g,f){g.save();g.translate(0,-34);g.rotate(f?.42:-.6);g.translate(0,30);
      side(g,{hip:[-22,-30],sh:[14,-32],arch:3,tail:[-36,-30,-54,-26,-62,f?-46:-16],
        legs:[[-20,-24,-38,-8],[14,-26,34,-10],[-24,-24,-44,-12],[14,-26,40,-16]],h:[32,-46,{look:.8,ears:.5,eyes:'wide'}]});g.restore()}},
    climb:{n:4,fps:9,d(g,f){const u=[0,1,0,-1][f]*7;
      group(g,[{l:[-12,-46,-40,-56,-35,-86+u],w:14},{l:[12,-46,40,-56,35,-86-u],w:14,c:O},{l:[-12,-16,-28,-14,-21,0-u*.8],w:15},{l:[12,-16,28,-14,21,0+u*.8],w:15,c:O},{e:[0,-31,25,26]},tuft(-22,-28,-10,7,.6),tuft(22,-28,10,7,.6),tuft(-19,-16,-8,9,.6,O),tuft(19,-16,8,9,.6)]);
      dot(g,[-35,-87+u,7,5.4],C);dot(g,[35,-87-u,7,5.4],M);dot(g,[-10,-36,9,9],O);dot(g,[13,-24,8,9],O);dot(g,[5,-41,7,5],C);
      plume(g,[0,-12,14+u,2,6-u,16]);head(g,0,-63,{back:1})}},
    stretch:{n:6,fps:6,d(g,f){const e=[0,.6,1,1,.6,.2][f];
      side(g,{hip:[-22,-32-e*3],sh:[12+e*4,-28+e*10],arch:-3*e,tail:[-34,-36,-50,-50,-40,-72],
        legs:[[-20,-24,-22,-5],[14,-22,22+e*18,-5],[-24,-24,-28,-5],[14,-20,16+e*18,-5]],h:[31+e*2,-46+e*17,{look:.6,eyes:e>.5?'closed':'open'}]})}},
    sleep:{n:6,fps:3,d(g,f){const b=S(f/6*TAU)*1.4;
      group(g,[{e:[-5,-21-b/2,41,20+b]},tuft(-38,-26,-12,1,.6),tuft(-30,-35,-9,-7,.6),tuft(-41,-13,-10,5,.6)]);
      for(const e of[[-28,-24-b,9,8,O],[-10,-33-b,10,6,C],[-13,-18,9,8,O],[4,-31-b,8,7,O]])dot(g,e.slice(0,4),e[4]);
      head(g,21,-22-b*.4,{eyes:'closed',tilt:.12});
      plume(g,[-36,-10,-24,-4,4,-9])}},
    peek:{n:6,fps:6,d(g,f){head(g,0,-12,{eyes:f==5?'closed':'wide',look:[0,0,-.7,-.7,0,0][f]})}},
    // child of the tile: (0,0) is a point on the tile's top edge, art hangs below it
    paw:{n:6,fps:14,d(g,f){const a=[.75,.5,.1,-.55,-.9,-.3][f],x=S(a)*98,y=Math.cos(a)*98;
      group(g,[{l:[6,-12,8+x*.25,y*.5,x,y],w:18,c:B},{e:[x,y,13,11],c:C}]);dot(g,[x,y+3,10,7],M);
      mark(g,[x-3.5,y+5,x-3.5,y+9],1.6,K);mark(g,[x+3.5,y+5,x+3.5,y+9],1.6,K);
      dot(g,[x*.45+5,y*.42,7,9,-a],O);dot(g,[x*.75+1,y*.72,6,7,-a],O);dot(g,[x*.22+5,y*.16,5,5],C)}},
    yarn:{n:8,fps:12,d(g,f){g.save();g.translate(0,-18);g.rotate(f/8*TAU);
      group(g,[{e:[0,0,16,16],c:'#ff5d8f'}]);g.beginPath();g.arc(0,0,16,0,TAU);g.clip();
      for(const [x,y,r]of[[-14,-8,16],[-14,-8,22],[14,10,14],[14,10,20],[-14,-8,10]]){g.strokeStyle='#b92a5e';g.lineWidth=2;g.beginPath();g.arc(x,y,r,0,TAU);g.stroke()}g.restore()}}
  };
  // light rim so a dark coat stays readable on the dark panel
  function halo(c,g,k){const t=document.createElement('canvas');t.width=t.height=c.width;const h=t.getContext('2d');h.drawImage(c,0,0);h.globalCompositeOperation='source-in';h.fillStyle='#f7dcb8';h.fillRect(0,0,t.width,t.height);
    g.save();g.setTransform(1,0,0,1,0,0);g.globalCompositeOperation='destination-over';for(let i=0;i<20;i++)g.drawImage(t,Math.cos(i/20*TAU)*2*k,Math.sin(i/20*TAU)*2*k);g.restore()}
  // bake a pose into tight, equal-sized frames plus an anchor
  function bake(name,scale=1){
    const p=poses[name],B=290,ox=145,oy=150,fr=[];let x0=B,y0=B,x1=0,y1=0;
    for(let f=0;f<p.n;f++){const c=document.createElement('canvas');c.width=c.height=B*scale;const g=c.getContext('2d',{willReadFrequently:true});g.scale(scale,scale);g.translate(ox,oy);p.d(g,f);if(name!='yarn')halo(c,g,scale);
      const d=g.getImageData(0,0,B*scale,B*scale).data;
      for(let y=0;y<B*scale;y++)for(let x=0;x<B*scale;x++)if(d[(y*B*scale+x)*4+3]>3){x0=Math.min(x0,x/scale|0);x1=Math.max(x1,x/scale|0);y0=Math.min(y0,y/scale|0);y1=Math.max(y1,y/scale|0)}
      fr.push(c)}
    const w=x1-x0+1,h=y1-y0+1;
    return {name,n:p.n,fps:p.fps,w,h,ax:ox-x0,ay:oy-y0,frames:fr.map(c=>{const o=document.createElement('canvas');o.width=w*scale;o.height=h*scale;o.getContext('2d').drawImage(c,-x0*scale,-y0*scale);return o})};
  }
  return {poses,bake};
})();

if (typeof module !== 'undefined') module.exports = CAT;
