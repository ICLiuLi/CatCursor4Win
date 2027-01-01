const {CatClips,CatPose,CatRig}=globalThis;
const silver=require('./silver_rest.cjs');
const stand=CatClips.clips.idle.pose(0);
const boardY=113;
const boardOrigin={x:51,z:9};
const boardLeft=-21, boardRight=39, boardBack=44, boardFront=58;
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
        const turn=motion(duration,t=>{
            if(customRoll){
                const p=customRoll.pose(i===0?t:1-t);
                p.fx.phase=(1+(phase+t*duration)%1)/3;
                return p;
            }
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
            adjustTail:(t,yaw)=>customRoll?customRoll.tail(t,yaw):t===0||t===1?restTail:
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

const devonSit=sitting();
const devonProne=pose(devonSit,{
    pelvis:{x:2,y:12,z:-19,roll:-.10},chest:{x:-3,y:10.5,z:13,roll:.14},
    head:{x:-3,y:31,z:24,yaw:.24,pitch:.02,roll:-.04},
    legFL:{x:8,y:-1,z:23,curl:.56},legFR:{x:-27,y:-25,z:26,curl:.33},
    legBL:{x:12,y:0,z:-19,curl:.74},legBR:{x:-10,y:0,z:-17,curl:.82},
    tail:{lift:-.93,side:-.05,curlUp:.16,curlSide:.24,ground:0},
});
const devonCurl=sleeping(pose(devonProne,{
    pelvis:{x:7,y:12,z:-13,roll:-.2},chest:{x:-5,y:11,z:4,roll:-.25},
    head:{x:4,y:16,z:15,yaw:.9,pitch:.23,roll:.25},
    legFL:{x:10,y:0,z:10,curl:1},legFR:{x:-5,y:0,z:12,curl:1},
    legBL:{x:13,z:1,curl:.9},legBR:{x:0,z:-7,curl:.9},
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

const devonBack=backPose(devonCurl,false);
const onBoard=()=>1;
const devonFoldedPaws={
    legFL:{x:10,y:2,z:10,curl:.92},legFR:{x:-1,y:2,z:11,curl:1},
    legBL:{x:11,y:3,z:-2,curl:.9},legBR:{x:-1,y:2,z:-8,curl:1},
};
const devonPawTiming=[
    ['legFR',.015,.19,.43,.88],
    ['legBR',.04,.23,.49,.92],
    ['legFL',.13,.40,.30,.82],
    ['legBL',.18,.46,.36,.87],
];
function devonSleepRoll(t){
    const roll=smooth((t-.15)/.70);
    const p=CatPose.lerp(devonCurl,devonBack,roll);
    const lean=Math.sin(Math.PI*roll)**2;
    // Move the shoulder and hip together across the contact side.
    p.root.x+=3*lean*Math.cos(restYaw);
    p.root.z-=3*lean*Math.sin(restYaw);
    p.head=blend({head:devonCurl.head},{head:devonBack.head},(t-.19)/.64).head;
    for(const [leg,first,last,release,settled] of devonPawTiming){
        const folded=blend({paw:devonCurl[leg]},{paw:devonFoldedPaws[leg]},(t-first)/(last-first)).paw;
        const loose=blend({paw:folded},{paw:devonBack[leg]},(t-release)/(settled-release)).paw;
        p[leg]=loose;
    }
    return p;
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
    {pose:devonSleepRoll,tail:devonSleepTail});

const turnYaw=Math.atan2(boardOrigin.x,boardOrigin.z)-restYaw;
const landingTurn=landingYaw-restYaw;
const turned=pose(stand,{
    root:{yaw:turnYaw},head:{pitch:-.52,y:52},
    tail:{lift:.15,side:.42,curlUp:.08,curlSide:.58},
});
const crouched=pose(turned,{
    pelvis:{y:13,z:-16},chest:{y:19,z:11},head:{y:41,z:23,pitch:-.62},
    legBL:{x:10,y:0,z:-16,curl:.58},legBR:{x:-10,y:0,z:-16,curl:.58},
});
const pushingOff=pose(crouched,{
    pelvis:{y:30,z:-19},chest:{y:50,z:6},head:{y:67,z:17,pitch:-.61},
    legFL:{x:9,y:43,z:31,curl:.03},legFR:{x:-10,y:38,z:30,curl:.12},
    legBL:{x:10,y:0,z:-16,curl:.03},legBR:{x:-10,y:0,z:-16,curl:.03},
    tail:{lift:-.36,side:.22,curlUp:.06,curlSide:.38,ground:0},
});
const gripping=pose(pushingOff,{
    pelvis:{y:1,z:-20},chest:{y:23,z:9},head:{y:46,z:24,pitch:-.25},
    legFL:{x:9,y:20,z:34,curl:.06},legFR:{x:-10,y:17,z:30,curl:.12},
    legBL:{x:9,y:-21,z:-29,curl:.19},legBR:{x:-10,y:-24,z:-30,curl:.22},
});
const atop=pose(stand,{
    root:{yaw:landingTurn},pelvis:{y:24,z:-19},chest:{y:21,z:9},head:{y:42,z:24,pitch:.06},
    legFL:{x:8,y:0,z:23,curl:.15},legFR:{x:-10,y:0,z:21,curl:.15},
    legBL:{x:10,y:0,z:-21,curl:.22},legBR:{x:-10,y:0,z:-20,curl:.22},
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
    for(const [leg,x,z,start] of boardGrip){
        const weight=smooth((t-start)/(.57-start))*(1-smooth((t-.64)/(landedAt-.64)));
        const dx=x-p.root.x, dz=z-p.root.z;
        // Undo the breed's foot-target proportions before applying the world-space grip.
        p[leg].x+=( (cos*dx-sin*dz)/.93-p[leg].x)*weight;
        p[leg].z+=( (sin*dx+cos*dz)/1.12-p[leg].z)*weight;
        p[leg].y+=((boardY-height)/1.2-p[leg].y)*weight;
    }
}

function turnOnBoard(u){
    const yaw=restYaw+landingTurn*(1-smooth(u));
    const p=pose(atop,{root:{yaw:yaw-restYaw}});
    p.head.yaw-=.12*Math.sin(Math.PI*u);
    p.pelvis.roll+=.045*Math.sin(4*Math.PI*u);
    p.chest.roll-=.05*Math.sin(4*Math.PI*u);
    // Each paw holds its old world-space contact until its turn to step.
    for(const [leg,offset] of [['legFL',0],['legBR',.10],['legFR',.17],['legBL',.25]]){
        const first=smooth((u-offset)/.34);
        const second=smooth((u-offset-.40)/.35);
        const pawYaw=restYaw+landingTurn*(1-(first+second)/2);
        const delta=pawYaw-yaw, x=atop[leg].x*.93, z=atop[leg].z*1.12;
        p[leg].x=(x*Math.cos(delta)+z*Math.sin(delta))/.93;
        p[leg].z=(z*Math.cos(delta)-x*Math.sin(delta))/1.12;
        p[leg].y+=4.8*(Math.sin(Math.PI*first)**2+Math.sin(Math.PI*second)**2);
    }
    return p;
}

function ascentSample(t){
    if(t>=landedAt){
        const facingSeat=turnOnBoard(1);
        const p=t<turnedAt?turnOnBoard((t-landedAt)/(turnedAt-landedAt)):
            blend(facingSeat,devonProne,(t-turnedAt)/(1-turnedAt));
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
    [.42, 51, boardY+3, 30,15,34, .37],
    [.54, 76, 99, 32,9,27, .37],
    [.69,100, 39, 30,5,23, .30],
    [.78,109, 12, 31,8,27, .20],
    [.86,115,  0, 28,17,36, .13],
    [1,boardExitDistance,0,25,27,50,0],
];
const descentPaws={
    // Paw locations in board coordinates, with vertical targets relative
    // to the floor. Each paw keeps its own contact and release time.
    legFL:[[.16,38,boardY+9],[.25,51,boardY],[.39,51,boardY],[.50,85,88],[.69,128,0],[.87,128,0]],
    legFR:[[.20,34,boardY+3],[.28,44,boardY+8],[.36,54,boardY],[.43,54,boardY],[.53,91,73],[.72,129,0],[.90,129,0]],
    legBL:[[.09,-21,boardY],[.29,30,boardY+10],[.41,49,boardY],[.49,49,boardY],
        [.52,57,boardY+5],[.56,66,boardY+8],[.65,69,59],[.76,91,19],[.86,101,0]],
    legBR:[[.15,-19,boardY],[.36,34,boardY+10],[.46,53,boardY],[.49,55,boardY+3],
        [.54,63,boardY+8],[.59,68,boardY+9],[.68,71,56],[.81,93,12],[.88,105,0]],
};
function track(points,t){
    const index=points.findIndex(([time])=>t<=time);
    if(index<=0)return points[index===0?0:points.length-1].slice(1);
    const [start,...a]=points[index-1], [end,...b]=points[index];
    const u=smooth((t-start)/(end-start));
    return a.map((value,i)=>value+(b[i]-value)*u);
}
function landing(from,t,yaw){
    const first=CatPose.lerp(stand,CatClips.clips.walk.pose(.25,yaw),.55);
    const [distance,height,pelvis,chest,head,pitch]=track(descentTrack,t);
    const tailClear=smooth((t-.37)/.18)*(1-smooth((t-.85)/.13));
    const reach=pose(stand,{
        pelvis:{y:pelvis,z:-18},chest:{y:chest,z:15},
        head:{pitch,y:head,z:29},
        tail:{lift:.12+.98*tailClear,side:.12,curlUp:.28+.95*tailClear,curlSide:.13,ground:0},
    });
    const p=blend(blend(from,reach,t/.26),first,(t-.89)/.11);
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
    }
    const end=smooth((t-.89)/.11);
    for(const leg of Object.keys(descentPaws))p[leg]=CatPose.lerp({paw:p[leg]},{paw:first[leg]},end).paw;
    p.root.x=boardOrigin.x+Math.sin(yaw)*distance;
    p.root.z=boardOrigin.z+Math.cos(yaw)*distance;
    return p;
}
const landingHeight=t=>track(descentTrack,t)[1];
const landingBoard=t=>1-smooth((t-.90)/.10);

function headTurn(side){
    return motion(3.4,t=>{
        const amount=smooth(Math.min(t*4,(1-t)*4));
        return pose(devonProne,{head:{yaw:devonProne.head.yaw+side*.57*amount,
            roll:devonProne.head.roll+side*.08*amount}});
    },{board:onBoard});
}

const devon={
    sitDown:motion(.42,t=>blend(stand,devonSit,t)),
    sit:still(devonSit),
    lieDown:motion(ascentSeconds,t=>ascentSample(ascentProgress(t)).pose,{
        board:t=>smooth((ascentProgress(t)-.02)/.31),
        height:t=>ascentSample(ascentProgress(t)).height,
        shadow:t=>1-smooth((ascentProgress(t)-.43)/.2),
        adjustTail:t=>t===1?undefined:(tail,r)=>restTail(tail,r,undefined,1-smooth((ascentProgress(t)-.22)/.27)),
    }),
    prone:perched({...still(devonProne),board:onBoard,adjustTail:()=>undefined}),
    lookLeft:perched({...headTurn(-1),adjustTail:()=>undefined}),
    lookRight:perched({...headTurn(1),adjustTail:()=>undefined}),
    doze:perched({...settleToSleep(devonProne,devonCurl),board:onBoard,
        adjustTail:(t,yaw)=>(tail,r)=>blendDevonSleepTail(tail,r,
            (points,radius)=>restTail(points,radius,undefined,smooth(t/.74)),yaw,smooth(t/.74))}),
    followFromSit:getUp(devonSit,.60),
    followFromProne:motion(.83,(t,yaw)=>landing(devonProne,t,yaw),
        {board:landingBoard,height:landingHeight,
            adjustTail:()=>undefined}),
    jumpAfterWake:motion(.76,(t,yaw)=>landing(stand,t,yaw),
        {board:landingBoard,height:landingHeight,adjustTail:()=>undefined}),
    cycle:devonCycle,
    boardApproach:takeoffAt/landedAt*climbSeconds/ascentSeconds,
    perched,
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
