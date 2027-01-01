/* Bake the same rig used by macOS. The Windows executable needs only the
   cropped PNG frames and their offsets, never Node or a browser. */
const {createCanvas} = require('@napi-rs/canvas');
const fs = require('node:fs');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {pipeline} = require('node:stream/promises');
const {setImmediate: yieldToNode} = require('node:timers/promises');
require('../../Resources/cat.js');
require('./cat_models.cjs');
const silverRest=require('./silver_rest.cjs');
const breedRest=require('./breed_rest.cjs');
const {sitSway,tiltSeatedHead}=require('./animation_tracks.cjs');
const yarn = Function(fs.readFileSync('../../Resources/yarn.js','utf8')+';return createYarn()')();
const [out, edition='base'] = process.argv.slice(2);
if(!out || !['base','full'].includes(edition))throw Error('Usage: node bake.cjs <directory> [base|full]');
const coats=edition==='full'?['black','orange','silver','devon','longhair']:['black','orange'];
fs.mkdirSync(out,{recursive:true});
const table = [], header = [];
const pngOffsets = new Map();
let pngBytes=0, pngFile;
let framesSinceYield=0;
const framesPerBatch=32;
const scale=2, origin=420, canvasSize=origin*2, tau=2*Math.PI;
const canvas = createCanvas(canvasSize,canvasSize), ctx=canvas.getContext('2d');
const small = createCanvas(1,1);
function paint(draw) {
    ctx.resetTransform();
    ctx.clearRect(0,0,canvasSize,canvasSize);
    ctx.save();
    ctx.translate(origin,origin);
    ctx.scale(scale,scale);
    draw(ctx);
    ctx.restore();
}
function measure() {
    const pixels=canvas.data();
    let x0=canvasSize,y0=canvasSize,x1=0,y1=0;
    for(let i=3;i<pixels.length;i+=4) {
        if(!pixels[i])continue;
        const x=(i>>2)%canvasSize,y=Math.floor(i/(4*canvasSize));
        x0=Math.min(x,x0);x1=Math.max(x,x1);
        y0=Math.min(y,y0);y1=Math.max(y,y1);
    }
    if(x0<=0||y0<=0||x1>=canvasSize-1||y1>=canvasSize-1||x0>x1)throw Error('clipped or blank frame');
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
        fs.writeFileSync(pngFile,png);
    }
    table.push([x0-origin,y0-origin,w,h,offset,png.length]);
}
async function clip(name,dirs,count,draw) {
    header.push('constexpr Clip '+name+'{'+[table.length,dirs,count].join(',')+'};');
    for(let d=0;d<dirs;d++)for(let f=0;f<count;f++){
        draw(tau*d/dirs,f,count);
        // Give Node time to release native pixel buffers between batches.
        if(++framesSinceYield>=framesPerBatch){
            framesSinceYield=0;
            await yieldToNode();
        }
    }
}
const drawQuestion=(g,model,t)=>{
    const appear=ease(Math.min(1,Math.max(0,(t-.07)/.13)));
    const fade=ease(Math.min(1,Math.max(0,(.91-t)/.18)));
    if(!appear || !fade)return;
    const left=CatRig.project(model.earL.tip),right=CatRig.project(model.earR.tip);
    const x=(left.x+right.x)/2+6;
    const y=Math.min(left.y,right.y)-7-4*appear;
    const pop=.68+.32*appear+.13*Math.sin(Math.PI*appear);
    g.save();
    g.translate(x,y);g.scale(pop,pop);
    g.globalAlpha*=appear*fade;
    g.lineCap='round';
    g.beginPath();g.moveTo(-3.8,-8);
    g.bezierCurveTo(-3.8,-13,4.8,-13,4.8,-8.5);
    g.bezierCurveTo(4.8,-5.4,.3,-5.6,.3,-2.9);
    g.strokeStyle='#f6f3e8';g.lineWidth=4.4;g.stroke();
    g.strokeStyle='#6e5137';g.lineWidth=2.25;g.stroke();
    g.beginPath();g.arc(.3,1.4,2.05,0,tau);g.fillStyle='#f6f3e8';g.fill();
    g.beginPath();g.arc(.3,1.4,1.12,0,tau);g.fillStyle='#6e5137';g.fill();
    g.restore();
};
const ease=t=>t*t*(3-2*t);
async function bakeCoat(coat) {
    const breed=breedRest[coat];
    if(coat==='orange')header.push('constexpr int coatOffset = '+table.length+';');
    if(coat!=='orange' && coat!=='black')header.push('constexpr int '+coat+'Offset = '+table.length+';');
    for(const [key,dirs,count] of [
        ['walk',16,24],['run',16,20],['stretch',16,1],
        ['pawLeft',8,15],['pawRight',8,15],['pawBoth',8,18],
        ['roll',8,26],['spinFall',8,64]
    ]) {
        const c=CatClips.clips[key];
        await clip(coat+'_'+key,dirs,count,(angle,f,n)=>{
            const yaw=dirs===1? -Math.PI/4 : angle;
            const t=f/(c.loop?n:Math.max(1,n-1));
            const pose=key==='stretch'?CatClips.stretchAt(t,24):c.pose(t,yaw);
            breed?.groundMotion?.(key,pose,t);
            pose.root.yaw+=yaw;
            capture(g=>CatRig.draw(g,pose,{coat}));
        });
    }

    const {idle, walk, run, sit, lieDown, sleep, wake} = CatClips.clips;
    const restYaw = -Math.PI/4;
    const standing = idle.pose(0);
    const seated = sit.pose(0);
    const renderPose=(g,pose,proneDetail,adjustTail)=>{
        const frontSeparation=coat==='orange'?.72*proneDetail:0;
        const model=CatRig.draw(g,pose,{coat,adjustTail,frontSeparation});
        if(proneDetail>0)drawFoldedLeg(g,model,proneDetail);
    };
    const drawPose = (pose, yaw, bounds, proneDetail=0, adjustTail) => {
        pose.root.yaw += yaw;
        capture(g=>renderPose(g,pose,proneDetail,adjustTail),bounds);
    };
    const drawFoldedLeg=(g,model,opacity)=>{
        const knee=CatRig.project(model.legBL.knee);
        const toe=CatRig.project(model.legBL.toe);
        const startX=knee.x+1,startY=knee.y-4;
        const endX=toe.x-2,endY=toe.y-4.5;
        const ink=coat==='black'?'64,64,64':'153,74,24';
        const stroke=g.createLinearGradient(startX,startY,endX,endY);
        stroke.addColorStop(0,`rgba(${ink},0)`);
        stroke.addColorStop(.25,`rgba(${ink},${opacity*.86})`);
        stroke.addColorStop(.70,`rgba(${ink},${opacity*.86})`);
        stroke.addColorStop(1,`rgba(${ink},0)`);
        g.save();
        g.strokeStyle=stroke;g.lineWidth=1.25;g.lineCap='round';
        g.beginPath();g.moveTo(startX,startY);
        g.bezierCurveTo(knee.x-6,knee.y-3,knee.x-7,toe.y-3.5,endX,endY);
        g.stroke();g.restore();
    };

    await clip(coat+'_idle',16,37,(yaw,f,n)=>{
        const pose=CatPose.make(standing);
        // The middle frame matches the last step. Ease at both reversals.
        const sway=-Math.cos(Math.PI*f/(n-1));
        pose.tail.side+=.18*sway;
        pose.tail.curlSide+=.34*sway;
        breed?.groundMotion?.('idle',pose,f/(n-1));
        drawPose(pose,yaw);
    });
    for(const [name, stride] of [['slowWalk',.55], ['lastStep',.22]]) {
        await clip(coat+'_'+name,16,16,(yaw,f,n)=>{
            const pose=CatPose.lerp(standing,walk.pose(f/n,yaw),stride);
            if(name==='lastStep')Object.assign(pose.tail,standing.tail);
            breed?.groundMotion?.(name,pose,f/n);
            drawPose(pose,yaw);
        });
    }
    for(const [name, gait, stride, count] of [
        ['pushLastStep',walk,.22,12],['pushSlowWalk',walk,.55,16],
        ['pushWalk',walk,1,20],['pushRun',run,1,20]
    ]) {
        await clip(coat+'_'+name,16,count,(yaw,f,n)=>{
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
            breed?.groundMotion?.(name,pose,phase);
            drawPose(pose,yaw);
        });
    }
    if(coat==='silver'||breedRest[coat]){
        const bakeRest=async (name,source,from=0,to=1,seconds=source.duration)=>{
            const count=seconds ? Math.max(2,Math.round(seconds*(source.loop?10:30))+(source.loop?0:1)) : 1;
            await clip(coat+'_'+name,1,count,(_,f,n)=>{
                const t=count===1?0:from+(to-from)*f/(source.loop?n:n-1);
                const adjust=source.adjustTail ? source.adjustTail(t,restYaw) :
                    name==='sitDown'?(tail,radius)=>silverRest.restTail(tail,radius,undefined,ease(t)):silverRest.restTail;
                const pose=source.pose(t,restYaw);
                pose.root.yaw+=restYaw;
                capture(g=>{
                    const board=source.board?.(t)??0;
                    breedRest.drawBoard(g,board);
                    const applyHeight=typeof source.height==='function'?source.height(t):source.height??0;
                    g.save();
                    g.translate(0,-Math.cos(CatRig.ELEVATION)*applyHeight);
                    pose.shadow.alpha*=source.shadow?.(t)??1-board;
                    CatRig.draw(g,pose,{coat,adjustTail:adjust});
                    g.restore();
                });
            });
            if(seconds)header.push('constexpr double '+coat+'_'+name+'Seconds = '+seconds+';');
        };
        const seatedSource=(breed||silverRest).sit;
        // Keep the first and last frame identical to the existing seated pose.
        await clip(coat+'_sit',1,85,(_,f,n)=>{
            const t=f/(n-1);
            const pose=seatedSource.pose(t,restYaw);
            const question=seatedSource.question?.(t)??t;
            const adjustTail=seatedSource.adjustTail?seatedSource.adjustTail(t,restYaw):silverRest.restTail;
            if(coat!=='devon')tiltSeatedHead(pose.head,sitSway(t));
            pose.root.yaw+=restYaw;
            capture(g=>{
                const model=CatRig.draw(g,pose,{coat,adjustTail});
                drawQuestion(g,model,question);
            });
        });
        const {frontSeconds,slowFrontSeconds,holdSeconds,rearHoldStart}=silverRest.wakeTiming;
        const bakeWake=async (suffix,fast,slow)=>{
            await bakeRest('wake'+suffix,fast,0,frontSeconds/fast.duration,frontSeconds);
            const fastAfter=fast.duration-frontSeconds-holdSeconds;
            const slowAfter=slow.duration-slowFrontSeconds-holdSeconds;
            await bakeRest('recover'+suffix,fast,1-fastAfter/fast.duration,1,fastAfter);
            const rearFrom=1-slowAfter/slow.duration;
            const rearPeak=rearFrom+rearHoldStart/slow.duration;
            const rearRelease=rearPeak+holdSeconds/slow.duration;
            await bakeRest('stretchRear'+suffix,slow,rearFrom,rearPeak,rearHoldStart);
            await bakeRest('rearRecover'+suffix,slow,rearRelease,1,slowAfter-rearHoldStart-holdSeconds);
        };
        if(breed){
            const restFirst=table.length;
            for(const name of ['sitDown','lieDown','prone','lookLeft','lookRight','doze','followFromSit','followFromProne']){
                await bakeRest(name,breed[name]);
            }
            if(breed.jumpAfterWake){
                await bakeRest('jumpAfterWake',breed.jumpAfterWake);
                const exit=CatRig.project({...breed.boardExit,y:0});
                header.push('constexpr double devon_boardExitX = '+exit.x+';');
                header.push('constexpr double devon_boardExitY = '+exit.y+';');
                header.push('constexpr double devon_boardApproach = '+breed.boardApproach+';');
            }
            const onRestSurface=breed.perched??(source=>source);
            for(const [i,state] of breed.cycle.entries()){
                await bakeRest('sleep'+i,onRestSurface(state.sleep));
                await bakeRest('turn'+i,onRestSurface(state.turn));
                const wake=slow=>{
                    let source=breed.wakeClip?.(state.base,state.phase,slow)??
                        silverRest.wakeClip(state.base,state.phase,slow,coat);
                    if(breed.wakeTail)source=breed.wakeTail(source);
                    return onRestSurface(breed.perched?{...source,board:()=>1}:source);
                };
                await bakeWake(i,wake(false),wake(true));
            }
            if(breed.perched){
                const restFrames=table.slice(restFirst);
                const top=Math.min(...restFrames.map(([,y])=>y))/scale;
                const right=Math.max(...restFrames.map(([x,,w])=>x+w))/scale;
                header.push('constexpr double devon_boardTop = '+(-top+2)+';');
                header.push('constexpr double devon_boardRight = '+(right+2)+';');
            }
            return;
        }
        for(const name of ['sitDown','lieDown','prone','lowerChin','chinDown','doze',
            'sleep','curlUp','curledSleep','rollOnBack','sleepOnBack','rollToProne',
            'followFromSit','followFromProne','followFromChinDown'])await bakeRest(name,silverRest[name]);
        header.push('constexpr double silver_slowFrontSeconds = '+slowFrontSeconds+';');
        header.push('constexpr double silver_frontHoldSeconds = '+holdSeconds+';');
        for(const suffix of ['Prone','Curl','Back']){
            await bakeWake(suffix,silverRest['wakeFrom'+suffix],silverRest['slowWakeFrom'+suffix]);
        }
        return;
    }
    await clip(coat+'_circle',1,96,(_,f,n)=>{
        const t=f/(n-1);
        const path=ease(t);
        const yaw=restYaw+tau*path;
        const stride=ease(Math.min(1,t/.12,(1-t)/.12));
        drawPose(CatPose.lerp(standing,walk.pose((path*3)%1,yaw),stride),yaw);
    });
    await clip(coat+'_sitDown',1,16,(_,f,n)=>{
        const t=f/(n-1);
        drawPose(CatPose.lerp(lieDown.pose(.28*t,restYaw),seated,ease(t)),restYaw);
    });
    const tailHeadings=tail=>tail.slice(1).map((point,i)=>
        Math.atan2(point.x-tail[i].x,point.z-tail[i].z));
    const tailStep=CatRig.DIM.tailLen/CatRig.DIM.tailN;
    const moveTailPoint=(point,prev,height,heading)=>{
        const reach=Math.sqrt(Math.max(.05,tailStep**2-(height-prev.y)**2));
        point.x=prev.x+reach*Math.sin(heading);
        point.y=height;
        point.z=prev.z+reach*Math.cos(heading);
    };
    const bendTailTip=(tail,amount)=>{
        if(!amount)return;
        const headings=tailHeadings(tail);
        const fixed=Math.floor(tail.length/2);
        for(let i=fixed+1;i<tail.length;i++){
            const tip=ease((i-fixed)/(tail.length-1-fixed));
            moveTailPoint(tail[i],tail[i-1],tail[i].y,headings[i-1]+amount*tip);
        }
    };
    await clip(coat+'_sit',1,85,(_,f,n)=>{
        const t=f/(n-1);
        const sway=sitSway(t);
        const pose=CatPose.make(seated);
        tiltSeatedHead(pose.head,sway);
        pose.root.yaw+=restYaw;
        capture(g=>{
            const model=CatRig.draw(g,pose,{coat,adjustTail:tail=>bendTailTip(tail,.66*sway)});
            drawQuestion(g,model,t);
        });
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
    Object.assign(lying.chest,{x:0,y:13.5,z:10});
    Object.assign(lying.head,{x:0,y:31,z:24,yaw:.15,pitch:.09,roll:.04});
    // The paws rest almost parallel, with the nearer paw slightly farther forward.
    Object.assign(lying.legFL,{x:9,y:0,z:49,curl:0});
    Object.assign(lying.legFR,{x:-9,y:0,z:44,curl:0});
    // Fold the hind legs beside the hips, with the rear paws tucked under the haunches.
    Object.assign(lying.legBL,{x:14,y:0,z:-15,curl:.78});
    Object.assign(lying.legBR,{x:-11,y:0,z:-18,curl:.82});
    Object.assign(lying.tail,{lift:-.35,side:.64,curlUp:0,curlSide:1.18});
    lying.eyes.open=.9;
    if(coat==='black'){
        lying.root.yaw=-.12;
        Object.assign(lying.pelvis,{y:13});
        Object.assign(lying.chest,{y:14,z:8});
        Object.assign(lying.head,{y:33,z:18,pitch:0});
        Object.assign(lying.legFL,{x:6,z:8,curl:1});
        Object.assign(lying.legFR,{x:-6,z:10,curl:1});
        lying.legBL.x=13;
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

    // Keep the base attached to the hips and settle the rest onto the world-space floor.
    // Blend the horizontal tail curves separately from the roll of the body.
    const restTailHeadings=pose=>{
        const oriented=CatPose.make(pose);
        oriented.root.yaw+=restYaw;
        return tailHeadings(CatRig.solve(oriented).tail);
    };
    const curledTail=restTailHeadings(sleeping), flatTail=restTailHeadings(bellyUp);
    const settleTail=(weight,roll,prone=0)=>{
        return (tail,radius)=>{
            if(weight===0)return;
            const headings=roll===undefined?tailHeadings(tail):curledTail.map((angle,i)=>
                angle+(flatTail[i]-angle)*roll);
            tail[0].y-=8.5*weight*prone;
            const startY=tail[0].y;
            for(let i=1;i<tail.length;i++){
                const prev=tail[i-1], point=tail[i], floor=radius(i)+.6-.38*prone;
                const height=floor+(startY-floor)*(1-ease(Math.min(1,i/(8-4.5*prone))));
                const y=point.y+(height-point.y)*weight;
                // Once on the floor, the prone tail stays loose in a shallow S.
                const along=(i-1)/(tail.length-2);
                const heading=headings[i-1];
                // Keep the tail root pointed out from the hip and reverse the prone curl.
                const reverse=2*CatPose.wrap(headings[0]-heading);
                const bend=prone*weight*(reverse-.12-.24*Math.sin(tau*along)+.18*ease(along));
                moveTailPoint(point,prev,y,heading+bend);
            }
        };
    };
    const sleepTail=settleTail(1);
    const proneTail=settleTail(1,undefined,1);
    const earFlick=t=>ease(Math.min(1,t/.24,(1-t)/.54));
    const earPose=(side,t)=>{
        const flick=earFlick(Math.min(1,t/.45));
        const pose=CatPose.make(lying);
        pose[side].pitch+=.27*flick;
        pose[side].splay+=.35*flick;
        pose.eyes.open-=.30*flick;
        return pose;
    };
    const earTail=(side,t)=>(tail,radius)=>{
        proneTail(tail,radius);
        // Start the tail once the ear is back at rest, keeping the tip on the floor.
        const tailPhase=Math.max(0,2*t-1);
        bendTailTip(tail,side*.43*earFlick(tailPhase));
    };
    const forelegsLowered=CatPose.make(lying);
    Object.assign(forelegsLowered.pelvis,{y:25,z:-18});
    Object.assign(forelegsLowered.chest,{y:16,z:8});
    Object.assign(forelegsLowered.head,{y:35,z:20});
    const reaching=coat==='black'?standing:CatPose.lerp(standing,lying,.8);
    Object.assign(forelegsLowered.legFL,reaching.legFL);
    Object.assign(forelegsLowered.legFR,reaching.legFR);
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
        ['lieDown',lieDownFrames,lieDownPose,false,t=>ease(Math.max(0,(t-.72)/.28)),
            t=>settleTail(ease(Math.max(0,(t-.48)/.52)),undefined,1)],
        ['earFlickLeft',19,t=>earPose('earL',t),false,()=>1,t=>earTail(1,t)],
        ['earFlickRight',19,t=>earPose('earR',t),false,()=>1,t=>earTail(-1,t)],
        ['doze',27,dozePose,false,t=>1-ease(t),t=>settleTail(1,undefined,1-ease(t))],
        ['sleep',sleepFrames,t=>sleepPose(sleeping,t),true,null,()=>sleepTail],
        ['sleepTurn',turnFrames,turnPose,false,null,t=>settleTail(1,ease(t))],
        ['sleepOnBack',sleepFrames,t=>sleepPose(bellyUp,t),true,null,()=>sleepTail]
    ];
    // Keep the same pixel grid through all rest poses and their transitions.
    let bedtimeBounds=[canvasSize,canvasSize,0,0];
    for(const [,count,poseAt,loop,detailAt,tailAt] of bedtimeClips){
        for(let f=0;f<count;f++){
            const t=f/(loop?count:count-1),pose=poseAt(t);
            pose.root.yaw+=restYaw;
            paint(g=>renderPose(g,pose,detailAt?.(t)??0,tailAt?.(t)));
            const [x0,y0,x1,y1]=measure();
            bedtimeBounds=[Math.min(bedtimeBounds[0],x0),Math.min(bedtimeBounds[1],y0),
                           Math.max(bedtimeBounds[2],x1),Math.max(bedtimeBounds[3],y1)];
            if(++framesSinceYield>=framesPerBatch){
                framesSinceYield=0;
                await yieldToNode();
            }
        }
    }
    for(const [name,count,poseAt,loop,foldAt,tailAt] of bedtimeClips){
        await clip(coat+'_'+name,1,count,(_,f,n)=>{
            const t=f/(loop?n:n-1);
            drawPose(poseAt(t),restYaw,bedtimeBounds,foldAt?foldAt(t):0,tailAt?.(t));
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
        await clip(coat+'_'+name,1,76,(_,f,n)=>{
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
            const adjustTail=t<.32?settleTail(1-ease(t/.32)):undefined;
            drawPose(pose,restYaw,f===0?bedtimeBounds:undefined,0,adjustTail);
        });
    }
    await clip(coat+'_wakeRearStretch',1,48,(_,f,n)=>{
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
async function bakeAtlas() {
    const temp=fs.mkdtempSync(path.join(out,'.bake-'));
    const pngPath=path.join(temp,'frames.pngs');
    const atlas=path.join(temp,'frames.bin');
    const clips=path.join(temp,'clips.h');
    try {
        pngFile=fs.openSync(pngPath,'w');
        try {
            for(const coat of coats)await bakeCoat(coat);
            yarn.bounds(-500,1000,-500,500,1,true);
            const b=yarn.b;
            b.x=b.z=0;
            await clip('ball',1,32,(_,f,n)=>{
                yarn.carry(b.x+tau*b.r/n,0,1/60);
                b.x=0;
                b.tail.forEach((p,i)=>{p.x=i*3.4;p.z=7*Math.sin(i*.62+tau*f/n)});
                capture(g=>yarn.draw(g));
            });
        } finally {
            fs.closeSync(pngFile);
        }
        const bytes=Buffer.alloc(table.length*24);
        table.forEach((row,i)=>{
            row[4]+=bytes.length;
            row.forEach((v,j)=>bytes.writeInt32LE(v,i*24+j*4));
        });
        fs.writeFileSync(atlas,bytes);
        await pipeline(fs.createReadStream(pngPath),fs.createWriteStream(atlas,{flags:'a'}));
        fs.writeFileSync(clips,header.join('\n'));
        fs.renameSync(atlas,path.join(out,'frames.bin'));
        fs.renameSync(clips,path.join(out,'clips.h'));
        console.log(table.length,'frames,',pngOffsets.size,'unique PNGs,',bytes.length+pngBytes,'bytes');
    } finally {
        for(const file of [pngPath,atlas,clips])fs.rmSync(file,{force:true});
        fs.rmdirSync(temp);
    }
}
bakeAtlas().catch(error=>{
    console.error(error);
    process.exitCode=1;
});
