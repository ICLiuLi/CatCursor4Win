const {CatClips,CatPose,CatRig}=globalThis;
const silver=require('./silver_rest.cjs');
const {composeClip,sitSway,tiltSeatedHead}=require('./animation_tracks.cjs');
const stand=CatClips.clips.idle.pose(0);
const boardY=113;
const boardOrigin={x:51,z:9};
const boardLeft=-25, boardRight=43, boardBack=57, boardFront=58;
const landingYaw=.88;
const boardExitDistance=126;
const restYaw=-Math.PI/4;
const frontPaws=['legFL','legFR'];
const smooth=t=>{
    const u=Math.max(0,Math.min(1,t));
    return u*u*(3-2*u);
};
const pose=(base,parts)=>CatPose.merge(CatPose.make(base),parts);
const still=base=>({pose:()=>CatPose.make(base)});
const motion=(duration,poseAt,extra={})=>({duration,pose:poseAt,...extra});
const blend=(a,b,t)=>CatPose.lerp(a,b,smooth(t));
const loop=(base,phase)=>motion(1,t=>pose(base,{fx:{phase:(1+(phase+t%1)%1)/3}}),{loop:true});
const sleeping=base=>pose(base,{eyes:{open:0},fx:{zzz:1}});
const restTail=silver.restTail;

function settleToSleep(base,asleep){
    return motion(1.1,t=>{
        const p=blend(base,asleep,t/.74);
        p.fx.zzz=smooth((t-.74)/.26);
        p.fx.phase=t/3;
        return p;
    });
}

function sleepCycle(coat,bases,durations,board=()=>0,customRoll){
    const phases=bases.map((_,i)=>1+durations.slice(0,i).reduce((a,b)=>a+b,0));
    return bases.map((base,i)=>{
        const next=bases[(i+1)%bases.length],duration=durations[i];
        const phase=i===bases.length-1?1-duration%1:phases[i];
        const turn=customRoll?.turn(i,phase,duration)??motion(duration,t=>{
            const rollingOnBack=next.root.roll>base.root.roll;
            const p=blend(base,next,(t-.12)/.76);
            // Let the far paws fold first. On the return, the lower paws
            // reach for the surface after the shoulders begin to roll.
            const timings=rollingOnBack
                ? [[0,.62],[.08,.75],[.12,.78],[.19,.86]]
                : [[.27,.87],[.38,.96],[.18,.79],[.27,.89]];
            for(const [i,leg] of ['legFL','legFR','legBL','legBR'].entries()){
                const [start,end]=timings[i];
                const u=smooth((t-start)/(end-start));
                p[leg]=CatPose.lerp({paw:base[leg]},{paw:next[leg]},u).paw;
                const tuck=Math.sin(Math.PI*u)**2;
                p[leg].x+=(i%2?1:-1)*3*tuck;
                p[leg].y+=3*tuck;
            }
            p.head=blend({head:base.head},{head:next.head},(t-.17)/.80).head;
            p.root.yaw=base.root.yaw+CatPose.wrap(next.root.yaw-base.root.yaw)*smooth((t-.29)/.62);
            // Roll over the near shoulder and hip, then settle back toward
            // the center. Keep this weight shift clear of both loop seams.
            const weightShift=Math.sin(Math.PI*smooth((t-.12)/.76))**2;
            const baseRoll=Math.min(base.root.roll,next.root.roll);
            const transfer=(rollingOnBack?1:-1)*(baseRoll>2?2.5:5);
            p.root.x+=transfer*weightShift*Math.cos(restYaw+p.root.yaw);
            p.root.z-=transfer*weightShift*Math.sin(restYaw+p.root.yaw);
            p.fx.phase=(1+(phase+t*duration)%1)/3;
            return p;
        },{
            adjustTail:(t,yaw)=>t===0||t===1?restTail:
                silver.blendRestTail(base,next,smooth(t),yaw,coat),
            board,
        });
        return {
            sleep:{...loop(base,phases[i]),board,adjustTail:customRoll?(_,yaw)=>customRoll.tail(0,yaw):undefined},
            turn, phase:(phases[i]-1)%1,
            base,
        };
    });
}

function getUp(from,seconds,tail=restTail){
    const phase=.25;
    return motion(seconds,(t,yaw)=>{
        const first=CatPose.lerp(stand,CatClips.clips.walk.pose(phase,yaw),.55);
        const p=blend(from,first,t);
        for(const [i,leg] of ['legBL','legBR',...frontPaws].entries()){
            const u=smooth((t-.09*i)/(1-.09*i));
            p[leg]=blend({paw:from[leg]},{paw:first[leg]},u).paw;
            p[leg].y+=3*Math.sin(Math.PI*u)**2;
        }
        return p;
    },{adjustTail:t=>t===1?undefined:(points,r)=>tail(points,r,undefined,1-smooth(t))});
}

function sitting(){
    return pose(CatClips.clips.sit.pose(0),{
        head:{yaw:.08,pitch:0,roll:0},tail:{lift:-.22,side:.85,curlUp:0,curlSide:.82},
    });
}

const devonSit=pose(sitting(),{
    pelvis:{y:16,z:-10},chest:{y:32,z:4},head:{y:57,z:13},
    legFL:{x:7,y:0,z:17},legFR:{x:-8,y:0,z:16},
    legBL:{x:13,y:0,z:3,curl:.34},legBR:{x:-13,y:0,z:4,curl:.30},
});
const devonSeatedClip=composeClip(()=>CatPose.make(devonSit),{
    head:t=>tiltSeatedHead({...devonSit.head},.88*sitSway(t)),
    tail:()=>devonSit.tail,
    adjustTail:()=>restTail,
    question:t=>t,
});
const devonProne=pose(devonSit,{
    pelvis:{x:3,y:11,z:-21,roll:-.13},chest:{x:-3,y:10.5,z:15,roll:.16},
    head:{x:-4,y:30,z:26,yaw:.26,pitch:.015,roll:-.06},
    legFL:{x:8,y:-1,z:23,curl:.54},legFR:{x:-30,y:-27,z:26,curl:.30},
    legBL:{x:12,y:0,z:-18,curl:.78},legBR:{x:-9,y:0,z:-22,curl:.88},
    tail:{lift:-.93,side:-.05,curlUp:.16,curlSide:.24,ground:0},
});
const devonCurl=sleeping(pose(devonProne,{
    pelvis:{x:9,y:12,z:-16,roll:-.24},chest:{x:-6,y:11,z:5,roll:-.27},
    head:{x:6,y:15,z:16,yaw:1.02,pitch:.22,roll:.27},
    legFL:{x:10,y:0,z:9,curl:1},legFR:{x:-4,y:0,z:12,curl:1},
    legBL:{x:12,z:2,curl:.94},legBR:{x:1,z:-6,curl:.97},
    tail:{lift:-.22,side:1.38,curlSide:2.35,ground:1},
}));

function backPose(base,variant){
    return sleeping(pose(base,{
        root:{roll:variant?2.95:2.68,pivotY:12,yaw:-.2},
        pelvis:{x:0,y:12,z:-22,roll:-.09},chest:{x:0,y:13,z:11,roll:.12},
        head:{x:-3,y:7,z:variant?35:30,yaw:variant?-.68:-.51,pitch:.15,roll:-1.27},
        legFL:{x:variant?17:11,y:variant?-7:-20,z:variant?35:4,curl:variant?.15:.9},
        legFR:{x:-13,y:variant?-11:-21,z:variant?26:-8,curl:variant?.32:.85},
        legBL:{x:variant?22:17,y:variant?-9:-16,z:variant?-43:-27,curl:variant?.18:.58},
        legBR:{x:-16,y:variant?-8:-19,z:variant?-36:-23,curl:variant?.22:.69},
        tail:{lift:-.25,side:.57,curlSide:.7,ground:1},
    }));
}

const devonBack=pose(backPose(devonCurl,false),{
    root:{roll:2.72,pivotY:12,yaw:-.17},
    pelvis:{x:1,y:12,z:-24,roll:-.14},chest:{x:-1,y:12,z:13,roll:.16},
    head:{x:-3,y:8,z:31,yaw:-.56,pitch:.14,roll:-1.23},
    legFL:{x:11,y:-20,z:8,curl:.87},legFR:{x:-12,y:-22,z:-5,curl:.94},
    legBL:{x:16,y:-17,z:-29,curl:.67},legBR:{x:-16,y:-20,z:-24,curl:.75},
});
const onBoard=()=>1;
const devonFoldedPaws={
    legFL:{x:9,y:2,z:9,curl:.92},legFR:{x:-1,y:3,z:10,curl:1},
    legBL:{x:12,y:4,z:0,curl:.95},legBR:{x:-2,y:3,z:-7,curl:1},
};
const devonPawTiming=[
    ['legFR',.015,.19,.43,.88],
    ['legBR',.04,.23,.49,.92],
    ['legFL',.13,.40,.30,.82],
    ['legBL',.18,.46,.36,.87],
];
const devonRollProgress=t=>smooth((t-.15)/.70);
const devonCurlBody={root:devonCurl.root,pelvis:devonCurl.pelvis,chest:devonCurl.chest};
const devonBackBody={root:devonBack.root,pelvis:devonBack.pelvis,chest:devonBack.chest};
function devonRollBody(t){
    const roll=devonRollProgress(t);
    const body=CatPose.lerp(devonCurlBody,devonBackBody,roll);
    const lean=Math.sin(Math.PI*roll)**2;
    // Move the shoulder and hip together across the contact side.
    body.root.x+=2.6*lean*Math.cos(restYaw);
    body.root.z-=2.6*lean*Math.sin(restYaw);
    return pose(devonCurl,body);
}
function devonSleepTurn(index,phase,duration){
    const inDirection=sample=>t=>sample(index===0?t:1-t);
    const paws=Object.fromEntries(devonPawTiming.map(([leg,first,last,release,settled])=>[leg,inDirection(t=>{
        const folded=blend({paw:devonCurl[leg]},{paw:devonFoldedPaws[leg]},(t-first)/(last-first)).paw;
        return blend({paw:folded},{paw:devonBack[leg]},(t-release)/(settled-release)).paw;
    })]));
    return composeClip(inDirection(devonRollBody),{
        head:inDirection(t=>blend({head:devonCurl.head},{head:devonBack.head},(t-.19)/.64).head),
        ...paws,
        tail:inDirection(t=>CatPose.lerp({tail:devonCurl.tail},{tail:devonBack.tail},devonRollProgress(t)).tail),
        fx:t=>({phase:(1+(phase+t*duration)%1)/3}),
        // The tail tucks forward in both turns. The Zs also run forward.
        adjustTail:devonSleepTail,
    },{duration,board:onBoard});
}
function devonSleepTail(t,yaw){
    const sweep=smooth((t-.10)/.56)*(1-smooth((t-.74)/.26));
    return (tail,radius)=>{
        const segments=tail.slice(1).map((point,i)=>{
            const prev=tail[i],u=i/(tail.length-2);
            return {
                length:Math.hypot(point.x-prev.x,point.y-prev.y,point.z-prev.z),
                // Leave the hip toward the front and let the tip curl in last.
                heading:yaw+1.20-1.95*u-.25*sweep*smooth(u),
            };
        });
        restTail(tail,radius,segments);
    };
}
function blendDevonSleepTail(tail,radius,original,yaw,amount){
    const settled=tail.map(point=>({...point}));
    devonSleepTail(0,yaw)(settled,radius);
    original(tail,radius);
    for(const [i,point] of tail.entries())for(const axis of ['x','y','z'])
        point[axis]+=(settled[i][axis]-point[axis])*amount;
}
const devonCycle=sleepCycle('devon',[devonCurl,devonBack],[3,3],onBoard,
    {turn:devonSleepTurn,tail:devonSleepTail});

const turnYaw=Math.atan2(boardOrigin.x,boardOrigin.z)-restYaw;
const landingTurn=landingYaw-restYaw;
const turned=pose(stand,{
    root:{yaw:turnYaw},head:{pitch:-.52,y:52},
    tail:{lift:.15,side:.42,curlUp:.08,curlSide:.58},
});
const crouched=pose(turned,{
    pelvis:{y:14,z:-19},chest:{y:20,z:11},head:{y:42,z:24,pitch:-.62},
    legBL:{x:10,y:0,z:-16,curl:.63},legBR:{x:-10,y:0,z:-17,curl:.59},
});
const pushingOff=pose(crouched,{
    pelvis:{y:29,z:-20},chest:{y:53,z:4},head:{y:66,z:19,pitch:-.62},
    legFL:{x:9,y:48,z:32,curl:.02},legFR:{x:-10,y:42,z:28,curl:.11},
    legBL:{x:10,y:0,z:-17,curl:.02},legBR:{x:-10,y:0,z:-19,curl:.05},
    tail:{lift:-.36,side:.22,curlUp:.06,curlSide:.38,ground:0},
});
const gripping=pose(pushingOff,{
    pelvis:{y:0,z:-20},chest:{y:24,z:12},head:{y:46,z:24,pitch:-.25},
    legFL:{x:9,y:20,z:34,curl:.06},legFR:{x:-10,y:17,z:31,curl:.12},
    legBL:{x:9,y:-22,z:-29,curl:.15},legBR:{x:-10,y:-25,z:-31,curl:.20},
});
const atop=pose(stand,{
    root:{yaw:landingTurn},pelvis:{y:24,z:-19},chest:{y:21,z:9},head:{y:42,z:24,pitch:.06},
    legFL:{x:8,y:0,z:24,curl:.15},legFR:{x:-9,y:0,z:22,curl:.16},
    legBL:{x:10,y:0,z:-21,curl:.22},legBR:{x:-9,y:0,z:-23,curl:.25},
    tail:{...devonProne.tail},
});

const takeoffAt=.43;
const landedAt=.76, turnedAt=.90;
const stages=[
    [0,devonSit,0,0], [.24,turned,0,0],
    [.36,crouched,0,0], [takeoffAt,pushingOff,0,0],
    [.56,gripping,.47,boardY-20],
    [.69,atop,.94,boardY+3], [landedAt,atop,1,boardY],
];
const climbSeconds=1.85, turnSeconds=.58, settleSeconds=.35;
const ascentSeconds=climbSeconds+turnSeconds+settleSeconds;

function ascentProgress(t){
    const seconds=t*ascentSeconds;
    if(seconds<climbSeconds)return seconds/climbSeconds*landedAt;
    const afterLanding=seconds-climbSeconds;
    if(afterLanding<turnSeconds)return landedAt+(turnedAt-landedAt)*afterLanding/turnSeconds;
    return Math.min(1,turnedAt+(1-turnedAt)*(afterLanding-turnSeconds)/settleSeconds);
}

// World-space targets along the lip. The shoulders move over the paws after contact.
const boardGrip=[
    ['legFL',36,25,.515], ['legFR',30,35,.535],
];
function holdBoardEdge(p,t,height){
    const yaw=p.root.yaw+restYaw;
    const sin=Math.sin(yaw),cos=Math.cos(yaw);
    p.devonPlanted={};
    for(const [leg,x,z,start] of boardGrip){
        const weight=smooth((t-start)/(.57-start))*(1-smooth((t-.64)/(landedAt-.64)));
        const dx=x-p.root.x, dz=z-p.root.z;
        // Undo the breed's foot-target proportions before applying the world-space grip.
        p[leg].x+=( (cos*dx-sin*dz)/.93-p[leg].x)*weight;
        p[leg].z+=( (sin*dx+cos*dz)/1.12-p[leg].z)*weight;
        p[leg].y+=((boardY-height)/1.2-p[leg].y)*weight;
        p.devonPlanted[leg]=weight;
    }
}

function turnOnBoard(u){
    const yaw=restYaw+landingTurn*(1-smooth(u));
    const p=pose(atop,{root:{yaw:yaw-restYaw}});
    p.head.yaw-=.12*Math.sin(Math.PI*u);
    p.pelvis.roll+=.045*Math.sin(4*Math.PI*u);
    p.chest.roll-=.05*Math.sin(4*Math.PI*u);
    // Each paw holds its old world-space contact until its turn to step.
    const extension=(atop.chest.z-atop.pelvis.z)*1.12/6;
    for(const [leg,offset] of [['legFL',0],['legBR',.10],['legFR',.17],['legBL',.25]]){
        const first=smooth((u-offset)/.34);
        const second=smooth((u-offset-.40)/.35);
        const pawYaw=restYaw+landingTurn*(1-(first+second)/2);
        const shift=leg.startsWith('legF')?extension:-extension;
        const delta=pawYaw-yaw, x=atop[leg].x*.93, z=atop[leg].z*1.12+shift;
        p[leg].x=(x*Math.cos(delta)+z*Math.sin(delta))/.93;
        p[leg].z=(z*Math.cos(delta)-x*Math.sin(delta)-shift)/1.12;
        p[leg].y+=4.8*(Math.sin(Math.PI*first)**2+Math.sin(Math.PI*second)**2);
    }
    return p;
}

function ascentSample(t){
    if(t>=landedAt){
        const facingSeat=turnOnBoard(1);
        const p=t<turnedAt?turnOnBoard((t-landedAt)/(turnedAt-landedAt)):
            settleOnBoard(facingSeat,(t-turnedAt)/(1-turnedAt));
        p.root.x=boardOrigin.x;p.root.z=boardOrigin.z;
        return {pose:p,height:boardY};
    }
    const index=stages.findIndex(([end],i)=>i>0&&t<=end);
    const [start,from,x0,y0]=stages[index-1], [end,to,x1,y1]=stages[index];
    const u=(t-start)/(end-start);
    const p=blend(from,to,u);
    if(index===1){
        for(const [i,leg] of ['legFL','legBR','legFR','legBL'].entries()){
            const step=smooth((u-i*.15)/.55);
            p[leg]=blend({paw:from[leg]},{paw:to[leg]},step).paw;
            p[leg].y+=4*Math.sin(Math.PI*step)**2;
        }
    }
    const flight=index===5?1-(1-u)**1.6:index===4?u*(2-u):smooth(u);
    const travel=x0+(x1-x0)*flight;
    p.root.x=boardOrigin.x*travel;
    p.root.z=boardOrigin.z*travel;
    // The initial rise is quick, then the rear feet swing up while the
    // front paws reach the top at board height.
    const height=y0+(y1-y0)*(index===4?u*(1.25-.25*u):flight);
    if(t>=boardGrip[0][3])holdBoardEdge(p,t,height);
    return {pose:p,height};
}

function settleOnBoard(from,t){
    const p=blend(from,devonProne,t);
    // Slide the wrist to the edge before letting the forepaw hang down.
    const reach=smooth(t/.57);
    const lower=smooth((t-.48)/.52);
    p.legFR.x=from.legFR.x+(devonProne.legFR.x-from.legFR.x)*reach;
    p.legFR.y=devonProne.legFR.y*lower;
    return p;
}

function perched(source){
    return {...source,height:boardY,pose:(t,yaw)=>{
        const p=source.pose(t,yaw);
        p.root.x+=boardOrigin.x;p.root.z+=boardOrigin.z;
        return p;
    }};
}

const descentTrack=[
    // phase, forward travel, height, pelvis, chest, head, head pitch
    [0,    0, boardY, 25,27,50, 0],
    [.28, 27, boardY, 27,24,44, .20],
    [.42, 51, boardY+4, 31,16,34, .39],
    [.54, 79, 99, 32,10,27, .43],
    [.69,103, 35, 30,9,26, .36],
    [.78,112, 10, 29,14,32, .22],
    [.86,120,  0, 28,20,39, .12],
    [1,boardExitDistance,0,25,27,50,0],
];
const descentPaws={
    // Paw locations in board coordinates, with vertical targets relative
    // to the floor. Each paw keeps its own contact and release time.
    legFL:[[.16,38,boardY+9],[.25,51,boardY],[.39,51,boardY],[.50,87,88],
        [.61,123,27],[.69,141,0],[.87,141,0]],
    legFR:[[.20,34,boardY+3],[.28,44,boardY+8],[.36,54,boardY],[.43,54,boardY],
        [.53,94,73],[.63,125,27],[.72,138,0],[.90,138,0]],
    legBL:[[.09,-21,boardY],[.29,30,boardY+10],[.41,49,boardY],[.49,49,boardY],
        [.52,57,boardY+5],[.56,66,boardY+8],[.65,69,59],[.76,91,24],[.86,101,13],[.92,106,0]],
    legBR:[[.15,-19,boardY],[.36,34,boardY+10],[.46,53,boardY],[.49,55,boardY+3],
        [.54,63,boardY+8],[.59,68,boardY+9],[.68,71,56],[.81,93,25],[.87,103,12],[.93,108,0]],
};
function track(points,t){
    const index=points.findIndex(([time])=>t<=time);
    if(index<=0)return points[index===0?0:points.length-1].slice(1);
    const [start,...a]=points[index-1], [end,...b]=points[index];
    const u=smooth((t-start)/(end-start));
    return a.map((value,i)=>value+(b[i]-value)*u);
}
function landing(from,t,yaw){
    const first=devonGroundMotion('slowWalk',CatPose.lerp(stand,CatClips.clips.walk.pose(.25,yaw),.55),.25);
    const [distance,height,pelvis,chest,head,pitch]=track(descentTrack,t);
    const tailClear=smooth((t-.37)/.18)*(1-smooth((t-.85)/.13));
    const reach=pose(stand,{
        pelvis:{y:pelvis,z:-18},chest:{y:chest,z:15},
        head:{pitch,y:head,z:29},
        tail:{lift:.12+.98*tailClear,side:.12,curlUp:.28+.95*tailClear,curlSide:.13,ground:0},
    });
    const p=blend(blend(from,reach,t/.26),first,(t-.71)/.29);
    p.devonPlanted={};
    const boardRetarget=smooth(t/.17)*(1-smooth((t-.89)/.11));
    for(const [i,leg] of ['legFL','legFR','legBL','legBR'].entries()){
        const keys=descentPaws[leg];
        const start=[0,from[leg].z*1.12,boardY+from[leg].y*1.2];
        const end=[1,boardExitDistance+first[leg].z*1.12,first[leg].y*1.2];
        const [z,y]=track([start,...keys,end],t);
        const air=smooth((t-.24)/.18)*(1-smooth((t-.78)/.12));
        const fromOutside=i===1&&from===devonProne;
        const gather=fromOutside?smooth((t-.20)/.14):smooth(t/.27);
        p[leg].x=from[leg].x+(first[leg].x-from[leg].x)*gather;
        p[leg].y=(y-height)/1.2;
        p[leg].z=(z-distance)/1.12;
        p[leg].curl=(1-air)*p[leg].curl+air*(i<2?.03:.18);
        // Blend from the lengthened perch stance onto the board-space path,
        // then return to the ordinary stride at the end.
        p.devonPlanted[leg]=boardRetarget;
    }
    for(const [i,leg] of Object.keys(descentPaws).entries()){
        const start=i<2?.89:.94;
        const end=smooth((t-start)/(1-start));
        p[leg]=CatPose.lerp({paw:p[leg]},{paw:first[leg]},end).paw;
    }
    p.root.x=boardOrigin.x+Math.sin(yaw)*distance;
    p.root.z=boardOrigin.z+Math.cos(yaw)*distance;
    return p;
}
const landingHeight=t=>track(descentTrack,t)[1];
const landingBoard=t=>1-smooth((t-.94)/.06);

function headTurn(side){
    return motion(3.4,t=>{
        const amount=smooth(Math.min(t*4,(1-t)*4));
        return pose(devonProne,{head:{yaw:devonProne.head.yaw+side*.55*amount,
            roll:devonProne.head.roll+side*.08*amount,pitch:devonProne.head.pitch-.045*amount}});
    },{board:onBoard});
}

function devonGroundMotion(name,p,t){
    // Keep the shared footfall timing and cursor interaction windows. Adjust
    // the stride around each paw's neutral target, not around the root.
    const walk=name==='walk'||name==='slowWalk'||name==='lastStep';
    const run=name==='run';
    const pushing=name.startsWith('push');
    if(name==='idle'){
        const sway=-Math.cos(Math.PI*t);
        p.tail.side-=.045*sway;
        p.tail.curlSide+=.12*sway;
    }
    if(name==='stretch'){
        p.chest.y-=1.8;
        p.head.pitch-=.045;
    }
    if(walk||run||pushing){
        if(run){
            // Keep the long back's silhouette stable through the gallop.
            // The shoulder pitch and separate paw trajectories carry the stride.
            const relaxedSpan=stand.chest.z-stand.pelvis.z;
            const span=p.chest.z-p.pelvis.z;
            const correction=.44*(span-relaxedSpan);
            p.chest.z-=correction;
            p.pelvis.z+=correction;
            p.head.z-=correction;
        }
        const stride=run||name==='pushRun'?1.12:1.04;
        for(const leg of ['legFL','legFR','legBL','legBR']){
            if(pushing&&frontPaws.includes(leg))continue;
            p[leg].z=stand[leg].z+(p[leg].z-stand[leg].z)*stride;
        }
        const strideWave=Math.sin(4*Math.PI*t);
        if(!pushing){
            p.chest.roll+=.035*strideWave;
            p.pelvis.roll-=.038*strideWave;
            p.head.pitch-=.016*strideWave;
        }
    }
    if(name==='roll'||name==='spinFall'){
        const tuck=smooth(Math.abs(CatPose.wrap(name==='roll'?p.root.pitch:p.root.roll))/.95);
        for(const leg of ['legFL','legFR','legBL','legBR']){
            p[leg].z*=1-.21*tuck;
            p[leg].curl+=(1-p[leg].curl)*.22*tuck;
        }
        p.head.pitch+=.09*tuck;
    }
    if(name==='pawLeft'||name==='pawRight'||name==='pawBoth'){
        const strike=Math.sin(Math.PI*t)**2;
        p.pelvis.y-=1.5*strike;
        p.head.pitch+=.038*strike;
        // Keep the chest's dipping angle and the original strike targets.
        // A small draw-back of the body reads as anticipation before contact.
        const axis=['x','y','z'];
        const delta=axis.map(key=>p.chest[key]-p.pelvis[key]);
        const standing=Math.hypot(...axis.map(key=>stand.chest[key]-stand.pelvis[key]));
        const span=Math.hypot(...delta);
        const scale=.82*((standing-2.5*strike)/span-1);
        for(const [i,key] of axis.entries()){
            p.chest[key]+=scale*delta[i];
            p.head[key]+=scale*delta[i];
        }
    }
    return p;
}

const devonPlantedStretch=pose(stand,{
    pelvis:{x:2,y:17,z:-20,roll:-.07},chest:{y:17,z:14,roll:-.09},
    head:{y:31,z:28,yaw:.12,pitch:.03,roll:.04},
    legFL:{x:8,y:0,z:41,curl:.03},legFR:{x:-8,y:0,z:39,curl:.04},
    legBL:{x:10,y:0,z:-22,curl:.08},legBR:{x:-10,y:0,z:-23,curl:.06},
    tail:{lift:-.18,side:.4,curlSide:.48},
});
const devonFrontStretch=pose(devonPlantedStretch,{
    pelvis:{x:0,y:32,z:-19,roll:0},chest:{y:9,z:14,roll:0},
    head:{y:18,z:29,pitch:-.19,roll:0},eyes:{open:.76},
});
const devonRearStretch=pose(devonFrontStretch,{
    pelvis:{y:21,z:-18},chest:{y:28,z:21},head:{y:45,z:33,pitch:-.04},
    legBL:{z:-36},legBR:{z:-37},
});

function devonWakeClip(base,phase,slow){
    const source=silver.wakeClip(base,phase,slow,'devon',{
        planted:devonPlantedStretch,front:devonFrontStretch,rear:devonRearStretch,
    });
    if(base!==devonBack)return source;
    return {...source,pose(t){
        const p=source.pose(t);
        if(!p.root.roll)return p;
        // While rolling off the back, lift the lower paws in board space.
        // Move the targets across the chest and keep the torso on the board.
        const coat=CatRig.coat;
        CatRig.coat='devon';
        try{
            for(let pass=0;pass<4;pass++){
                const model=CatRig.solve(p);
                const upX=model._.F.vec({x:1,y:0,z:0}).y;
                const upY=model._.F.vec({x:0,y:1,z:0}).y;
                let adjusted=false;
                for(const leg of ['legFL','legFR','legBL','legBR']){
                    const clearance=2.4-model[leg].foot.y;
                    if(clearance<=0)continue;
                    p[leg].x+=clearance*upX/.93;
                    p[leg].y+=clearance*upY/1.2;
                    adjusted=true;
                }
                if(!adjusted)break;
            }
            return p;
        }finally{
            CatRig.coat=coat;
        }
    }};
}

function devonSitDown(t){
    const p=blend(stand,devonSit,t);
    const u=smooth(t/.90);
    p.pelvis=CatPose.lerp({pelvis:stand.pelvis},{pelvis:devonSit.pelvis},u).pelvis;
    for(const [leg,start,end] of [['legBR',.03,.64],['legBL',.14,.76],['legFR',.54,.93],['legFL',.62,1]]){
        const step=smooth((t-start)/(end-start));
        p[leg]=CatPose.lerp({paw:stand[leg]},{paw:devonSit[leg]},step).paw;
        p[leg].y+=3.5*4*step*(1-step);
    }
    return p;
}

function devonDoze(t){
    const p=blend(devonProne,devonCurl,t/.74);
    for(const [leg,start,end] of [['legFR',.03,.48],['legFL',.15,.59],['legBR',.21,.68],['legBL',.29,.74]]){
        const step=smooth((t-start)/(end-start));
        p[leg]=CatPose.lerp({paw:devonProne[leg]},{paw:devonCurl[leg]},step).paw;
        p[leg].y+=2.8*4*step*(1-step);
    }
    p.head=blend({head:devonProne.head},{head:devonCurl.head},(t-.20)/.54).head;
    p.eyes.open=1-smooth((t-.30)/.44);
    p.fx.zzz=smooth((t-.74)/.26);
    p.fx.phase=t/3;
    return p;
}

const devon={
    groundMotion:devonGroundMotion,
    sitDown:motion(.42,devonSitDown),
    sit:devonSeatedClip,
    lieDown:motion(ascentSeconds,t=>ascentSample(ascentProgress(t)).pose,{
        board:t=>smooth((ascentProgress(t)-.02)/.31),
        height:t=>ascentSample(ascentProgress(t)).height,
        shadow:t=>1-smooth((ascentProgress(t)-.43)/.2),
        adjustTail:t=>t===1?undefined:(tail,r)=>restTail(tail,r,undefined,1-smooth((ascentProgress(t)-.22)/.27)),
    }),
    prone:perched({...still(devonProne),board:onBoard,adjustTail:()=>undefined}),
    lookLeft:perched({...headTurn(-1),adjustTail:()=>undefined}),
    lookRight:perched({...headTurn(1),adjustTail:()=>undefined}),
    doze:perched(motion(1.1,devonDoze,{board:onBoard,
        adjustTail:(t,yaw)=>(tail,r)=>blendDevonSleepTail(tail,r,
            (points,radius)=>restTail(points,radius,undefined,smooth(t/.74)),yaw,smooth(t/.74))})),
    followFromSit:getUp(devonSit,.60),
    followFromProne:motion(.83,(t,yaw)=>landing(devonProne,t,yaw),
        {board:landingBoard,height:landingHeight,
            adjustTail:()=>undefined}),
    jumpAfterWake:motion(.76,(t,yaw)=>landing(stand,t,yaw),
        {board:landingBoard,height:landingHeight,adjustTail:()=>undefined}),
    cycle:devonCycle,
    boardApproach:takeoffAt/landedAt*climbSeconds/ascentSeconds,
    perched,
    wakeClip:devonWakeClip,
    wakeTail:(source)=>({...source,adjustTail:(t,yaw)=>{
        const original=source.adjustTail(t,yaw);
        const amount=1-smooth(t/.20);
        return amount?(tail,radius)=>blendDevonSleepTail(tail,radius,original??restTail,yaw,amount):original;
    }}),
    boardExit:{
        x:boardOrigin.x+Math.sin(restYaw)*boardExitDistance,
        z:boardOrigin.z+Math.cos(restYaw)*boardExitDistance,
    },
};

const longSit=sitting();
const longProne=pose(longSit,{
    root:{roll:1.12,pivotY:9,yaw:-.12},
    pelvis:{x:2,y:11,z:-19,roll:-.16},chest:{x:0,y:12,z:10,roll:.08},
    head:{x:4,y:23,z:23,yaw:.14,pitch:.07,roll:-.42},
    legFL:{x:13,y:0,z:27,curl:.25},legFR:{x:-11,y:0,z:33,curl:.15},
    legBL:{x:16,y:-3,z:-19,curl:.43},legBR:{x:-12,y:0,z:-16,curl:.53},
    tail:{lift:-.3,side:1.05,curlSide:1.48,ground:1},
});
const sideSleep=sleeping(pose(longProne,{
    root:{roll:1.25},head:{y:16,z:25,pitch:.16,roll:-.25},
    legFL:{z:22,curl:.42},legBR:{z:-12,curl:.72},
}));
const longBack=backPose(sideSleep,false), longRelaxed=backPose(sideSleep,true);
const longCycle=sleepCycle('longhair',[sideSleep,longBack,longRelaxed],[3,3,3]);

function earFlick(side){
    return motion(.6,t=>{
        const p=CatPose.make(longProne);
        const flick=smooth(Math.min(t/.24,(1-t)/.62));
        p[side].pitch+=.31*flick;p[side].splay+=.27*flick;
        return p;
    });
}

const longhair={
    sitDown:motion(.48,t=>blend(stand,longSit,t)),
    sit:still(longSit),
    lieDown:motion(1.9,t=>blend(longSit,longProne,t)),
    prone:still(longProne),
    lookLeft:earFlick('earL'),lookRight:earFlick('earR'),
    doze:settleToSleep(longProne,sideSleep),
    followFromSit:getUp(longSit,.65), followFromProne:getUp(longProne,.78),
    cycle:longCycle,
};

function drawBoard(g,amount){
    if(amount<=0)return;
    const corner=(x,z)=>CatRig.project({
        x:boardOrigin.x+(x-z)*Math.SQRT1_2,y:boardY,z:boardOrigin.z+(x+z)*Math.SQRT1_2,
    });
    const top=[corner(boardLeft,-boardBack),corner(boardRight,-boardBack),
        corner(boardRight,boardFront),corner(boardLeft,boardFront)];
    const edge=top.slice(1);
    const front=[...edge,...edge.slice().reverse().map(({x,y})=>({x,y:y+5}))];
    const draw=points=>{
        g.beginPath();
        g.moveTo(points[0].x,points[0].y);
        for(const p of points.slice(1))g.lineTo(p.x,p.y);
        g.closePath();
    };
    g.save();
    g.globalAlpha*=amount;
    g.lineJoin='round';
    draw(top);
    g.lineWidth=2;g.strokeStyle='#f6f6f3';g.stroke();
    g.fillStyle='#a68a76';g.fill();
    draw(front);
    g.fillStyle='#776052';g.fill();
    g.lineWidth=1.2;g.strokeStyle='#e5ded5';g.stroke();
    g.restore();
}

module.exports={devon,longhair,drawBoard};
