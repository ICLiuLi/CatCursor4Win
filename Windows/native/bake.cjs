/* Bake the same rig used by macOS. The Windows executable needs only the
   cropped PNG frames and their offsets, never Node or a browser. */
const {createCanvas} = require('@napi-rs/canvas');
const fs = require('node:fs');
const path = require('node:path');
const {createHash} = require('node:crypto');
require('../../Resources/cat.js');
const yarn = Function(fs.readFileSync('../../Resources/yarn.js','utf8')+';return createYarn()')();
const out = process.argv[2];
fs.mkdirSync(out,{recursive:true});
const table = [], frames = [], header = [];
const pngOffsets = new Map();
let pngBytes=0;
const scale=2, origin=300, tau=2*Math.PI;
const canvas = createCanvas(600,600), ctx=canvas.getContext('2d');
const small = createCanvas(1,1);
function paint(draw) {
    ctx.resetTransform();
    ctx.clearRect(0,0,600,600);
    ctx.save();
    ctx.translate(origin,origin);
    ctx.scale(scale,scale);
    draw(ctx);
    ctx.restore();
}
function measure() {
    const pixels=canvas.data();
    let x0=600,y0=600,x1=0,y1=0;
    for(let i=3;i<pixels.length;i+=4) {
        if(!pixels[i])continue;
        const x=(i>>2)%600,y=Math.floor(i/2400);
        x0=Math.min(x,x0);x1=Math.max(x,x1);
        y0=Math.min(y,y0);y1=Math.max(y,y1);
    }
    if(x0<=0||y0<=0||x1>=599||y1>=599||x0>x1)throw Error('clipped or blank frame');
    return [x0,y0,x1,y1];
}
function capture(draw, bounds) {
    paint(draw);
    const [x0,y0,x1,y1]=bounds||measure();
    const w=x1-x0+1,h=y1-y0+1;
    small.width=w;small.height=h;
    small.getContext('2d').drawImage(canvas,x0,y0,w,h,0,0,w,h);
    const png=small.toBuffer('image/png',{compressionLevel:9});
    const key=createHash('sha256').update(png).digest('hex');
    let offset=pngOffsets.get(key);
    if(offset===undefined){
        offset=pngBytes;
        pngOffsets.set(key,offset);
        pngBytes+=png.length;
        frames.push(png);
    }
    table.push([x0-origin,y0-origin,w,h,offset,png.length]);
}
function clip(name,dirs,count,draw) {
    header.push('constexpr Clip '+name+'{'+[table.length,dirs,count].join(',')+'};');
    for(let d=0;d<dirs;d++)for(let f=0;f<count;f++)draw(tau*d/dirs,f,count);
}
for(const coat of ['black','orange']) {
    if(coat==='orange')header.push('constexpr int coatOffset = '+table.length+';');
    for(const [key,dirs,count] of [
        ['walk',16,24],['run',16,20],['idle',16,6],['stretch',16,1],
        ['pawLeft',8,15],['pawRight',8,15],['pawBoth',8,18],
        ['roll',8,26],['spinFall',8,64]
    ]) {
        const c=CatClips.clips[key];
        clip(coat+'_'+key,dirs,count,(angle,f,n)=>{
            const yaw=dirs===1? -Math.PI/4 : angle;
            const t=f/(c.loop?n:n-1);
            const pose=key==='stretch'?CatClips.stretchAt(t,24):c.pose(t,yaw);
            pose.root.yaw+=yaw;
            capture(g=>CatRig.draw(g,pose,{coat}));
        });
    }

    const {idle, walk, run, sit, lieDown, sleep, wake} = CatClips.clips;
    const restYaw = -Math.PI/4;
    const standing = idle.pose(0);
    const seated = sit.pose(0);
    const ease = t => t*t*(3-2*t);
    const drawPose = (pose, yaw, bounds, foldedLeg=0) => {
        pose.root.yaw += yaw;
        capture(g => {
            const model=CatRig.draw(g,pose,{coat});
            if(foldedLeg>0)drawFoldedLeg(g,model,foldedLeg);
        },bounds);
    };
    const drawFoldedLeg=(g,model,opacity)=>{
        const knee=CatRig.project(model.legBL.knee);
        const paw=CatRig.project(model.legBL.paw);
        const startX=knee.x+2,startY=knee.y-6;
        const endX=paw.x+.5,endY=paw.y+1;
        const ink=coat==='black'?'55,55,55':'171,85,27';
        const stroke=g.createLinearGradient(startX,startY,endX,endY);
        stroke.addColorStop(0,`rgba(${ink},0)`);
        stroke.addColorStop(.28,`rgba(${ink},${opacity*.92})`);
        stroke.addColorStop(.74,`rgba(${ink},${opacity*.92})`);
        stroke.addColorStop(1,`rgba(${ink},0)`);
        g.save();
        g.strokeStyle=stroke;g.lineWidth=1.4;g.lineCap='round';
        g.beginPath();g.moveTo(startX,startY);
        g.bezierCurveTo(knee.x-10,knee.y-7,paw.x-12,paw.y-1,endX,endY);
        g.stroke();g.restore();
    };

    for(const [name, stride] of [['slowWalk',.55], ['lastStep',.22]]) {
        clip(coat+'_'+name,16,16,(yaw,f,n)=>{
            drawPose(CatPose.lerp(standing,walk.pose(f/n,yaw),stride),yaw);
        });
    }
    for(const [name, gait, stride, count] of [
        ['pushLastStep',walk,.22,12],['pushSlowWalk',walk,.55,16],
        ['pushWalk',walk,1,20],['pushRun',run,1,20]
    ]) {
        clip(coat+'_'+name,16,count,(yaw,f,n)=>{
            const phase=f/n;
            const pose=CatClips.stretchAt(phase,24);
            const step=gait.pose(phase,yaw);
            for(const leg of ['legBL','legBR']) {
                const foot=step[leg];
                pose[leg].y+=stride*foot.y;
                pose[leg].z+=.85*stride*(foot.z-standing[leg].z);
                pose[leg].curl+=stride*foot.curl;
            }
            pose.pelvis.y+=.45*stride*(step.pelvis.y-standing.pelvis.y);
            drawPose(pose,yaw);
        });
    }
    clip(coat+'_circle',1,96,(_,f,n)=>{
        const t=f/(n-1);
        const path=ease(t);
        const yaw=restYaw+tau*path;
        const stride=ease(Math.min(1,t/.12,(1-t)/.12));
        drawPose(CatPose.lerp(standing,walk.pose((path*3)%1,yaw),stride),yaw);
    });
    clip(coat+'_sitDown',1,16,(_,f,n)=>{
        const t=f/(n-1);
        drawPose(CatPose.lerp(lieDown.pose(.28*t,restYaw),seated,ease(t)),restYaw);
    });
    clip(coat+'_sit',1,14,(_,f,n)=>{
        drawPose(sit.pose(.25*Math.sin(Math.PI*f/(n-1))),restYaw);
    });

    const sleepFrames=10, lieDownFrames=32, turnFrames=52;
    const sleeping=sleep.pose(0);
    Object.assign(sleeping.pelvis,{x:11,y:12,z:-11});
    Object.assign(sleeping.chest,{x:-5,y:11.5,z:1});
    Object.assign(sleeping.head,{x:4,y:12.5,z:15,yaw:1.05,pitch:.30,roll:.30});
    Object.assign(sleeping.legFL,{x:11,y:0,z:8,curl:1});
    Object.assign(sleeping.legFR,{x:-3,y:0,z:11,curl:1});
    Object.assign(sleeping.legBL,{x:16,y:0,z:1,curl:.9});
    Object.assign(sleeping.legBR,{x:1,y:0,z:-7,curl:.9});
    Object.assign(sleeping.tail,{lift:-.22,side:1.55,curlSide:2.5});

    const lying=lieDown.pose(.55,restYaw);
    Object.assign(lying.pelvis,{x:0,y:12,z:-18});
    Object.assign(lying.chest,{x:0,y:15,z:9});
    Object.assign(lying.head,{x:0,y:34,z:22,yaw:.15,pitch:.02,roll:.04});
    Object.assign(lying.legFL,{x:9,y:0,z:31,curl:0});
    Object.assign(lying.legFR,{x:-9,y:0,z:29,curl:0});
    Object.assign(lying.legBL,{x:14,y:0,z:-13,curl:.72});
    Object.assign(lying.legBR,{x:-11,y:0,z:-17,curl:.8});
    Object.assign(lying.tail,{lift:-.10,side:.85,curlSide:1.15});
    lying.eyes.open=.9;
    if(coat==='black'){
        lying.root.yaw=-.12;
        Object.assign(lying.pelvis,{y:13});
        Object.assign(lying.chest,{y:14,z:8});
        Object.assign(lying.head,{y:33,z:18,pitch:0});
        Object.assign(lying.legFL,{x:6,z:8,curl:1});
        Object.assign(lying.legFR,{x:-6,z:10,curl:1});
        Object.assign(lying.legBL,{x:13});
    }
    const bellyUp=CatPose.make(sleeping);
    Object.assign(bellyUp.root,{roll:2.88,yaw:-Math.PI/4-.14,pivotY:13,y:1.5});
    Object.assign(bellyUp.pelvis,{x:0,y:13,z:-27});
    Object.assign(bellyUp.chest,{x:0,y:14,z:12});
    Object.assign(bellyUp.head,{x:-4,y:8,z:34,yaw:.2,pitch:-.22,roll:-.7});
    Object.assign(bellyUp.legFL,{x:11,y:-17,z:14,curl:1});
    Object.assign(bellyUp.legFR,{x:-10,y:-20,z:20,curl:.95});
    Object.assign(bellyUp.legBL,{x:18,y:-12,z:-19,curl:.7});
    Object.assign(bellyUp.legBR,{x:-22,y:-10,z:-29,curl:.6});
    Object.assign(bellyUp.tail,{lift:.02,side:-1.1,curlSide:1.3});
    const forelegsLowered=CatPose.make(lying);
    Object.assign(forelegsLowered.pelvis,{y:25,z:-18});
    Object.assign(forelegsLowered.chest,{y:16,z:8});
    Object.assign(forelegsLowered.head,{y:35,z:20});
    if(coat==='black'){
        Object.assign(forelegsLowered.legFL,standing.legFL);
        Object.assign(forelegsLowered.legFR,standing.legFR);
    }
    Object.assign(forelegsLowered.legBL,standing.legBL);
    Object.assign(forelegsLowered.legBR,standing.legBR);
    const sleepPose=(base,phase)=>{
        const pose=CatPose.make(base);
        // The three Zs are spaced a third of a phase apart.
        pose.fx.phase=phase/3;
        return pose;
    };
    const lieDownPose=t=>{
        if(t<.48)return CatPose.lerp(standing,forelegsLowered,ease(t/.48));
        return CatPose.lerp(forelegsLowered,lying,ease((t-.48)/.52));
    };
    const dozePose=t=>{
        const pose=CatPose.lerp(lying,sleeping,ease(t));
        pose.fx.zzz=ease(Math.max(0,(t-.55)/.45));
        return pose;
    };
    const turnPose=t=>{
        const pose=CatPose.lerp(sleeping,bellyUp,ease(t));
        const shift=Math.sin(Math.PI*t)**2;
        pose.root.x+=5*shift;
        pose.root.pivotY+=1.5*shift;
        pose.legFL.x-=3*shift;pose.legFR.x+=3*shift;
        pose.legFL.y+=4*shift;pose.legFR.y+=4*shift;
        return pose;
    };
    const bedtimeClips=[
        ['lieDown',lieDownFrames,lieDownPose,false,t=>ease(Math.max(0,(t-.72)/.28))],
        ['doze',27,dozePose,false,t=>1-ease(t)],
        ['sleep',sleepFrames,t=>sleepPose(sleeping,t),true],
        ['sleepTurn',turnFrames,turnPose],
        ['sleepOnBack',sleepFrames,t=>sleepPose(bellyUp,t),true]
    ];
    // Use one pixel grid for lying down, breathing, and changing sleeping positions.
    let bedtimeBounds=[600,600,0,0];
    for(const [,count,poseAt,loop] of bedtimeClips){
        for(let f=0;f<count;f++){
            const pose=poseAt(f/(loop?count:count-1));
            pose.root.yaw+=restYaw;
            paint(g=>CatRig.draw(g,pose,{coat}));
            const [x0,y0,x1,y1]=measure();
            bedtimeBounds=[Math.min(bedtimeBounds[0],x0),Math.min(bedtimeBounds[1],y0),
                           Math.max(bedtimeBounds[2],x1),Math.max(bedtimeBounds[3],y1)];
        }
    }
    for(const [name,count,poseAt,loop,foldAt] of bedtimeClips){
        clip(coat+'_'+name,1,count,(_,f,n)=>{
            const t=f/(loop?n:n-1);
            drawPose(poseAt(t),restYaw,bedtimeBounds,foldAt?foldAt(t):0);
        });
    }
    const rise=wake.pose(.36,restYaw);
    const frontStretch=wake.pose(.60,restYaw);
    frontStretch.pelvis.y=43;
    frontStretch.pelvis.z=-24;
    frontStretch.chest.y=7;
    frontStretch.chest.z=17;
    frontStretch.head.y=16;
    frontStretch.head.z=34;
    frontStretch.head.pitch=-.38;
    frontStretch.legFL.z=49;
    frontStretch.legFR.z=46;
    frontStretch.legBL.z=-23;
    frontStretch.legBR.z=-22;
    for(const [name,initial] of [['wake',sleeping],['wakeFromBack',bellyUp]]){
        clip(coat+'_'+name,1,76,(_,f,n)=>{
            const t=f/(n-1);
            let pose;
            if(t<.32){
                const u=ease(t/.32);
                pose=CatPose.lerp(initial,rise,u);
                if(initial===bellyUp){
                    const tuck=Math.sin(Math.PI*u);
                    pose.legFL.z+=7*tuck;
                    pose.legFR.z+=5*tuck;
                    pose.head.y+=4*tuck;
                }
            }else if(t<.64){
                pose=CatPose.lerp(rise,frontStretch,ease((t-.32)/.32));
            }else{
                pose=CatPose.lerp(frontStretch,standing,ease(Math.max(0,(t-.80)/.20)));
            }
            drawPose(pose,restYaw,f===0?bedtimeBounds:undefined);
        });
    }
    clip(coat+'_wakeRearStretch',1,48,(_,f,n)=>{
        const t=f/(n-1);
        const pose=idle.pose(0);
        const reach=ease(Math.min(1,t/.42,(1-t)/.38));
        for(const leg of ['legBL','legBR']) {
            pose[leg].z-=24*reach;
        }
        pose.pelvis.y-=8*reach;
        pose.pelvis.z+=reach;
        pose.chest.y-=1.5*reach;
        pose.chest.z+=7*reach;
        pose.head.y-=2*reach;
        pose.head.z+=7*reach;
        pose.head.pitch-=.08*reach;
        pose.tail.lift-=.2*reach;
        pose.tail.side+=.32*reach;
        drawPose(pose,restYaw);
    });
}
yarn.bounds(-500,1000,-500,500,1,true);
const b=yarn.b;
b.x=b.z=0;
clip('ball',1,32,(_,f,n)=>{
    yarn.carry(b.x+tau*b.r/n,0,1/60);
    b.x=0;
    b.tail.forEach((p,i)=>{p.x=i*3.4;p.z=7*Math.sin(i*.62+tau*f/n)});
    capture(g=>yarn.draw(g));
});
const bytes=Buffer.alloc(table.length*24);
table.forEach((row,i)=>{
    row[4]+=bytes.length;
    row.forEach((v,j)=>bytes.writeInt32LE(v,i*24+j*4));
});
fs.writeFileSync(path.join(out,'frames.bin'),Buffer.concat([bytes,...frames]));
fs.writeFileSync(path.join(out,'clips.h'),header.join('\n'));
console.log(table.length,'frames,',frames.length,'unique PNGs,',bytes.length+pngBytes,'bytes');
