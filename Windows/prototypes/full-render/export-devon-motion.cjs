// One-time importer for the old authoring rig. No renderer, canvas or image inputs.
// The shipped motion resource and clip header are sufficient for C++ builds.
'use strict';
const fs=require('node:fs'),path=require('node:path'),zlib=require('node:zlib');
const native=path.resolve(__dirname,'../../native');
const destination=path.resolve(__dirname,'../native-devon');
require('../../../Resources/cat.js');
const model=fs.readFileSync(path.join(native,'cat_models.cjs'),'utf8');
const defs=model.slice(model.indexOf("const legs ="));
if(!defs.startsWith('const legs ='))throw Error('Rig import anchor changed');
Function('module',defs)({exports:{}});
const silverRest=require('../../native/silver_rest.cjs');
const breedRest=require('../../native/breed_rest.cjs');
const {sitSway,tiltSeatedHead}=require('../../native/animation_tracks.cjs');
const source=fs.readFileSync(path.join(native,'bake.cjs'),'utf8').replaceAll('\r','');
const body=source.slice(source.indexOf('const ease=t=>'),source.indexOf('            if(breed.perched){'))
    .replace('breedRest.drawBoard(g,board);','record.board=board;')
    .replace('g.translate(0,-Math.cos(CatRig.ELEVATION)*applyHeight);','record.height=applyHeight;');
const rows=[],clips=[],header=[],table={length:14108};
const V=v=>[v.x,v.y,v.z],axis=[{x:1,y:0,z:0},{x:0,y:1,z:0},{x:0,y:0,z:1}];
const record={};
const dummy={save(){},restore(){}};
CatRig.coat='devon';
CatRig.draw=(_,pose,style)=>{
    const m=CatRig.solve(pose);
    if(style.adjustTail)style.adjustTail(m.tail,m._.tr);
    record.pose=pose;record.model=m;return m;
};
const tailRadius=Array.from({length:13},(_,i)=>3.45+(1.25-3.45)*Math.pow(i/12,.9));
function sample(draw,angle,f,n){
    Object.assign(record,{model:null,question:0,board:0,height:0});
    draw(angle,f,n);
    const {model:m,pose:p}=record;
    const {eyes,fx,root}=p;
    const vectors=[m.root,m.pelvis,m.spine,m.chest,m._.mid,m._.neckCtl,m._.back,
        m.head,m.headAxes.x,m.headAxes.y,m.headAxes.z,...axis.map(m._.F.vec)];
    for(const leg of [m.legFL,m.legFR,m.legBL,m.legBR]){
        const right={x:leg.dir.z,y:0,z:-leg.dir.x},len=Math.hypot(right.x,right.z);
        vectors.push(leg.hip,leg.knee,leg.paw,leg.foot,leg.toe,m._.F.vec(leg.dir),
            m._.F.vec(len>1e-8?{x:right.x/len,y:0,z:right.z/len}:axis[0]));
    }
    for(let i=0;i<13;i++)if(Math.abs(m._.tr(i)-tailRadius[i])>.001)throw Error('Tail radius changed');
    if(fx.hearts||fx.meow||fx.purr||p.spinner.alpha)throw Error('Unexpected FX');
    const floats=[...vectors.flatMap(V),...m.tail.flatMap(V),m._.up,m._.sl,root.roll,
        p.earL.pitch,p.earL.splay+.045,p.earR.pitch+.045,p.earR.splay-.045,
        eyes.open,eyes.lookX,eyes.lookY,eyes.happy,eyes.dizzy,eyes.phase,p.mouth.open,
        p.shadow.alpha,p.shadow.scale,fx.stars,fx.impactL,fx.impactR,fx.zzz,fx.phase,
        record.board,record.height,record.question];
    if(!floats.every(Number.isFinite))throw Error('Invalid data');
    // Remove only the input yaw. Keep any authored turn or roll.
    const c=Math.cos(angle),s=Math.sin(angle);
    for(let i=0;i<55*3;i+=3){
        const x=floats[i],z=floats[i+2];floats[i]=x*c-z*s;floats[i+2]=x*s+z*c;
    }
    return floats;
}
function clip(name,dirs,count,draw){
    const side=name==='devon_pawLeft'?1:name==='devon_pawRight'?-1:0;
    const both=name==='devon_pawBoth';
    const variants=side?13:both?17:1;
    clips.push({name,first:table.length,dirs,count,base:rows.length,variants,side});
    table.length+=dirs*count;
    for(let i=0;i<count;i++)for(let j=0;j<variants;j++){
        const param=side?j*.1-.6:both?j/8-1:0;
        const yaw=side?Math.asin(-side*param):Math.asin(param);
        rows.push(sample(draw,yaw,i,count));
    }
}
const drawQuestion=(_g,_model,t)=>{record.question=t;};
const bake=Function('clip','capture','silverRest','breedRest','record','table','header','sitSway','tiltSeatedHead','drawQuestion',
    'const tau=2*Math.PI;'+body+'return;}}};return bakeCoat;')(
    clip,draw=>draw(dummy),silverRest,breedRest,record,table,header,sitSway,tiltSeatedHead,drawQuestion);
bake('devon').then(()=>{
    if(clips.length!==37||table.length!==19029)throw Error('Unexpected clip layout');
    const width=rows[0].length;
    if(width!==189||rows.some(row=>row.length!==width))throw Error('Unexpected joint format '+width);
    const raw=Buffer.from(new Float32Array(rows.flat()).buffer);
    const output=Buffer.alloc(8);output.write('DV01');output.writeUInt32LE(rows.length,4);
    fs.writeFileSync(path.join(destination,'devon.motion'),Buffer.concat([output,zlib.deflateSync(raw,{level:9})]));
    fs.writeFileSync(path.join(destination,'motion.inc'),clips.map(c=>
        '    {'+[c.first,c.dirs,c.count,c.base,c.variants,c.side].join(',')+'}, // '+c.name).join('\n')+'\n');
    console.log(clips.length+' clips, '+rows.length+' skeletal keys, '+width+' floats each');
});
