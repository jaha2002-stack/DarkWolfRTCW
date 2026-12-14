// CPU model of the accepted SpanEdgeAA and candidate contour fit. Grayscale binary analytic fixtures; not GPU validation.
function benchmark(){
 const N=48, clamp=(x,a=0,b=1)=>Math.max(a,Math.min(b,x)),dirs=[[1,0],[-1,0],[0,1],[0,-1]];
 const at=(a,x,y)=>a[clamp(y,0,N-1)*N+clamp(x,0,N-1)];
 function bil(a,x,y){const ix=Math.floor(x),iy=Math.floor(y),u=x-ix,v=y-iy;return (at(a,ix,iy)*(1-u)+at(a,ix+1,iy)*u)*(1-v)+(at(a,ix,iy+1)*(1-u)+at(a,ix+1,iy+1)*u)*v;}
 function span(a,x,y){
 const m=at(a,x,y),n=at(a,x,y-1),e=at(a,x+1,y),s=at(a,x,y+1),w=at(a,x-1,y),lo=Math.min(m,n,e,s,w),hi=Math.max(m,n,e,s,w),r=hi-lo;
 if(r<Math.max(.025,hi*.1))return m;
 const nw=at(a,x-1,y-1),ne=at(a,x+1,y-1),sw=at(a,x-1,y+1),se=at(a,x+1,y+1);
 const h=Math.abs(nw+sw-2*w)+2*Math.abs(n+s-2*m)+Math.abs(ne+se-2*e)>=Math.abs(nw+ne-2*n)+2*Math.abs(w+e-2*m)+Math.abs(sw+se-2*s);
 const neg=h?n:w,pos=h?s:e,gn=Math.abs(neg-m),gp=Math.abs(pos-m),negative=gn>=gp,g=Math.max(gn,gp);
 if(g<.0125)return m;
 const nx=h?0:negative?-1:1,ny=h?(negative?-1:1):0,tx=h?1:0,ty=h?0:1,mid=(m+(negative?neg:pos))*.5;
 const ds=[],vs=[],done=[];
 for(const sign of [-1,1])for(const d of [1,2,3,4,6,10,16]){
 const qx=x+nx*.5+sign*tx*d,qy=y+ny*.5+sign*ty*d,v=bil(a,qx,qy)-mid,found=Math.abs(v)>=g*.25||qx<0||qy<0||qx>N-1||qy>N-1;
 if(found||d===16){ds.push(d);vs.push(v);done.push(found);break;}
 }
 const j=ds[0]<=ds[1]?0:1;
 let off=done[j]&&Math.abs(vs[j])>=g*.25&&((vs[j]<0)!=(m<mid))?clamp(.5-Math.min(...ds)/Math.max(ds[0]+ds[1],1),0,.45):0;
 let sub=clamp(Math.abs((2*(n+e+s+w)+nw+ne+sw+se)/12-m)/Math.max(r,1e-5));sub=sub*sub*(3-2*sub);off=Math.max(off,.12*sub*sub);
 return bil(a,x+nx*off,y+ny*off);
 }
 function fit(a,x,y,nx,ny){
 const m=at(a,x,y),p=at(a,x+nx,y+ny),d=p-m;if(Math.abs(d)<.04)return null;
 const tx=ny,ty=nx,bounds=[];
 for(const j of [0,-2,-1,1,2]){
 let first=99,prev=false;
 for(let k=-3;k<=3;k++){
 const qx=x+tx*j+nx*k,qy=y+ty*j+ny*k;if(qx<0||qx>=N||qy<0||qy>=N)return null;
 const v=(a[qy*N+qx]-m)/d;if(Math.min(Math.abs(v),Math.abs(v-1))>.20)return null;
 const side=v>.5;if((k===-3&&side)||(prev&&!side)||(k===3&&!side))return null;
 if(side&&first===99)first=k-1;prev=side;
 }
 bounds[j+2]=first;
 }
 if(bounds[2]!==0||Math.max(...bounds)===Math.min(...bounds))return null;
 let low=-1,high=1;
 for(let i=0;i<5;i++)for(let j=i+1;j<5;j++){const dd=bounds[j]-bounds[i],dist=j-i;low=Math.max(low,(dd-1)/dist);high=Math.min(high,(dd+1)/dist);}
 if(low>high+1e-6)return null;
 const slope=(low+high)*.5;let lo=-100,hi=100;
 for(let j=-2;j<=2;j++){lo=Math.max(lo,bounds[j+2]-slope*j);hi=Math.min(hi,bounds[j+2]+1-slope*j);}
 if(lo>hi+1e-6)return null;
 const b=(lo+hi)*.5,k=Math.abs(slope),a0=.5-b-k*.5,a1=.5-b+k*.5;
 const prim=t=>.5*Math.max(t,0)**2-.5*Math.max(t-1,0)**2;
 const weight=clamp(k>1e-5?(prim(a1)-prim(a0))/k:clamp(.5-b),0,.5);
 return {value:m+d*weight,width:hi-lo,contrast:Math.abs(d)};
 }
 function morph(a,x,y,old){
 let best=null;
 for(const [nx,ny] of dirs){const f=fit(a,x,y,nx,ny);if(f&&(!best||f.width<best.width||(f.width===best.width&&f.contrast>best.contrast)))best=f;}
 return best?.value!==undefined?.75*best.value+.25*old:old;
 }
 const cases={edge:(u,v,t)=>u>t,thin:(u,v,t)=>Math.abs(u-t)<.65,corner:(u,v,t)=>u>t&&v>t,wide:(u,v,t)=>Math.abs(u-t)<2.2};
 const rows=[];
 for(const [name,shape] of Object.entries(cases)){
 let oldSum=0,newSum=0,wins=0,worse=0;
 for(let deg=0;deg<90;deg+=5)for(const t of [-.4,-.2,0,.2,.4]){
 const c=Math.cos(deg*Math.PI/180),s=Math.sin(deg*Math.PI/180),a=new Float64Array(N*N);
 const f=(x,y)=>+shape(x*c+y*s,-x*s+y*c,t);
 for(let y=0;y<N;y++)for(let x=0;x<N;x++)a[y*N+x]=f(x-N/2+.5,y-N/2+.5);
 let eo=0,en=0;
 for(let y=5;y<N-5;y++)for(let x=5;x<N-5;x++){
 const m=at(a,x,y),edge=dirs.some(([dx,dy])=>at(a,x+dx,y+dy)!==m);
 const xx=x-N/2+.5,yy=y-N/2+.5,u=xx*c+yy*s,v=-xx*s+yy*c;
 let ref=m;
 // Only pixels within one pixel of an analytic boundary can have partial coverage.
 const near=name==="edge"?Math.abs(u-t)<1:name==="corner"?(Math.abs(u-t)<1||Math.abs(v-t)<1):Math.abs(Math.abs(u-t)-(name==="thin"?.65:2.2))<1;
 if(near){ref=0;for(let j=0;j<24;j++)for(let i=0;i<24;i++)ref+=f(xx+(i+.5)/24-.5,yy+(j+.5)/24-.5);ref/=576;}
 const old=edge?span(a,x,y):m,newValue=edge?morph(a,x,y,old):m;
 if(!Number.isFinite(newValue)||newValue<0||newValue>1)throw Error("invalid output");
 eo+=Math.abs(old-ref);en+=Math.abs(newValue-ref);
 }
 oldSum+=eo;newSum+=en;if(en<eo-1e-8)wins++;if(en>eo+1e-8)worse++;
 }
 rows.push({name,cases:90,oldError:oldSum,newError:newSum,reduction:1-newSum/oldSum,wins,worse});
 }
 for(const value of [0,.1,.5,1]){const a=new Float64Array(N*N).fill(value);if(morph(a,24,24,span(a,24,24))!==value)throw Error("flat changed");}
 if(rows[0].reduction<.30||rows[2].reduction<.20||rows[3].reduction<.25||Math.abs(rows[1].newError-rows[1].oldError)>1e-8)throw Error("Morphological quality gate failed "+JSON.stringify(rows));
 return rows;
}
console.log(JSON.stringify(benchmark(),null,2));
