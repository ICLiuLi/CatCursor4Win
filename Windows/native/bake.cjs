/* Bake the same rig used by macOS. The Windows executable needs only the
   cropped PNG frames and their offsets, never Node or a browser. */
const {createCanvas} = require('@napi-rs/canvas');
const fs = require('node:fs');
const path = require('node:path');
require('../../Resources/cat.js');
const yarn = Function(fs.readFileSync('../../Resources/yarn.js','utf8')+';return createYarn()')();
const out = process.argv[2];
fs.mkdirSync(out,{recursive:true});
const table = [], frames = [], header = [];
const scale=2, origin=300, tau=2*Math.PI;
const canvas = createCanvas(600,600), ctx=canvas.getContext('2d');
const small = createCanvas(1,1);
function capture(draw) {
    ctx.resetTransform();
    ctx.clearRect(0,0,600,600);
    ctx.save();
    ctx.translate(origin,origin);
    ctx.scale(scale,scale);
    draw(ctx);
    ctx.restore();
    const pixels=canvas.data();
    let x0=600,y0=600,x1=0,y1=0;
    for(let i=3;i<pixels.length;i+=4) {
        if(!pixels[i])continue;
        const x=(i>>2)%600,y=Math.floor(i/2400);
        x0=Math.min(x,x0);x1=Math.max(x,x1);
        y0=Math.min(y,y0);y1=Math.max(y,y1);
    }
    if(x0<=0||y0<=0||x1>=599||y1>=599||x0>x1)throw Error('clipped or blank frame');
    const w=x1-x0+1,h=y1-y0+1;
    small.width=w;small.height=h;
    small.getContext('2d').drawImage(canvas,x0,y0,w,h,0,0,w,h);
    const png=small.toBuffer('image/png');
    table.push([x0-origin,y0-origin,w,h,0,png.length]);
    frames.push(png);
}
function clip(name,dirs,count,draw) {
    header.push('constexpr Clip '+name+'{'+[frames.length,dirs,count].join(',')+'};');
    for(let d=0;d<dirs;d++)for(let f=0;f<count;f++)draw(tau*d/dirs,f,count);
}
for(const coat of ['black','orange']) {
    if(coat==='orange')header.push('constexpr int coatOffset = '+frames.length+';');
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
    const drawPose = (pose, yaw) => {
        pose.root.yaw += yaw;
        capture(g => CatRig.draw(g,pose,{coat}));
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
        const yaw=restYaw+2*tau*path;
        const stride=ease(Math.min(1,t/.12,(1-t)/.12));
        drawPose(CatPose.lerp(standing,walk.pose((path*6)%1,yaw),stride),yaw);
    });
    clip(coat+'_sitDown',1,16,(_,f,n)=>{
        const t=f/(n-1);
        drawPose(CatPose.lerp(lieDown.pose(.28*t,restYaw),seated,ease(t)),restYaw);
    });
    clip(coat+'_sit',1,14,(_,f,n)=>{
        drawPose(sit.pose(.25*Math.sin(Math.PI*f/(n-1))),restYaw);
    });
    clip(coat+'_lieDown',1,32,(_,f,n)=>{
        const t=f/(n-1);
        const pose=lieDown.pose(.4+.6*t,restYaw);
        drawPose(CatPose.lerp(standing,pose,ease(Math.min(1,t/.22))),restYaw);
    });
    clip(coat+'_sleep',1,36,(_,f,n)=>{
        const t=f/n;
        const pose=sleep.pose(0);
        pose.chest.y+=.25*Math.sin(Math.PI*t)**2;
        pose.fx.phase=t;
        drawPose(pose,restYaw);
    });
    clip(coat+'_wake',1,44,(_,f,n)=>{
        const t=f/(n-1);
        const phase=t<.49 ? .50*t/.49 :
            t<.69 ? .50+.11*(t-.49)/.20 : .61+.39*(t-.69)/.31;
        drawPose(wake.pose(phase,restYaw),restYaw);
    });
    clip(coat+'_wakeRearStretch',1,42,(_,f,n)=>{
        const t=f/(n-1);
        const pose=idle.pose(0);
        const reach=u=>Math.sin(Math.PI*Math.max(0,Math.min(1,u)))**2;
        const left=reach(t/.58);
        const right=reach((t-.42)/.58);
        for(const [leg,amount] of [['legBL',left],['legBR',right]]) {
            pose[leg].z-=14*amount;
            pose[leg].y+=4*amount;
            pose[leg].curl+=.28*amount;
        }
        pose.pelvis.z+=3*(left+right);
        pose.pelvis.roll+=.10*(left-right);
        pose.chest.y-=2*(left+right);
        pose.tail.side+=.22*(left-right);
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
let offset=table.length*24;
const bytes=Buffer.alloc(offset);
table.forEach((row,i)=>{
    row[4]=offset;offset+=row[5];
    row.forEach((v,j)=>bytes.writeInt32LE(v,i*24+j*4));
});
fs.writeFileSync(path.join(out,'frames.bin'),Buffer.concat([bytes,...frames]));
fs.writeFileSync(path.join(out,'clips.h'),header.join('\n'));
console.log(frames.length,'frames,',offset,'bytes');
