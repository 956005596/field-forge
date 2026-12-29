// An example producer. FF reads the emitted JSON, never executes this file.
// node tools/skyworks.mjs observatory | ./ff render - --draft --out /tmp/tower.png
const materials = {
  limestone: {base:'#E3CEAB',rim:'#FBF3D7',specular_gain:0.1},
  night: {base:'#232E58',rim:'#4675A1',metallic:0.25,specular_gain:0.3},
  jade: {base:'#178587',rim:'#56E6DE',metallic:0.36,roughness:0.4},
  trim: {base:'#DE8E34',rim:'#FFE390',metallic:0.62,roughness:0.35},
  glass: {base:'#FFB549',emissive:[0.86,0.35,0.08],specular_gain:0.2},
  star: {base:'#99FFFF',emissive:[0.25,0.65,0.77],rim:'#FFFFFF'},
  blue: {base:'#244881',rim:'#518DD6',specular_gain:0.16},
  pearl: {base:'#A5DCE2',rim:'#F0E6B6',specular_gain:0.12},
  ink: {base:'#101538',rim:'#30374C',specular_gain:0.1}
};
const box = (at,size,mat,rad=0.06)=>({type:'box',at,size,mat,rad});
const drum = (y,r,height,mat)=>({type:'cylinder',at:[0,y,0],r,height,mat});
const orb = (at,r,mat)=>({type:'sphere',at,r,mat});
const oval = (at,radii,mat,rot_deg=[0,0,0])=>({type:'ellipsoid',at,radii,mat,rot_deg});
const ring = (at,major_r,minor_r,mat,rot_deg=[0,0,0])=>({type:'torus',at,major_r,minor_r,mat,rot_deg});
const line = (a,b,ra,rb,mat)=>({type:'tapered_capsule',a,b,ra,rb,mat});
const wheel = (count,child)=>({repeat:{count,turn_deg:[0,360/count,0]},children:[child]});
const use = (name,at,scale=1)=>({use:name,at,scale});
const defs = {
  lantern: {children:[
    drum(0.12,1.2,0.24,'night'), drum(0.31,1.14,0.14,'trim'), drum(1.22,0.98,1.72,'night'),
    wheel(8,box([0,1.27,0.96],[0.27,1.16,0.11],'glass',0.045)),
    drum(2.06,1.15,0.16,'trim'),drum(2.22,1.26,0.18,'night'),
    oval([0,2.28,0],[1.12,1.16,1.12],'jade'),ring([0,2.47,0],1.1,0.053,'trim'),
    {type:'cone',base_center:[0,3.27,0],height:0.88,r_base:0.26,r_tip:0.04,mat:'trim'},
    orb([0,4.13,0],0.13,'star')
  ]},
  orrery: {children:[
    orb([0,0,0],0.55,'star'),
    ring([0,0,0],1.1,0.095,'trim',[82,0,20]),
    ring([0,0,0],1.58,0.085,'trim',[28,15,-24]),
    ring([0,0,0],1.88,0.065,'trim',[115,-12,-42]),
    orb([1.45,-0.56,-0.48],0.21,'glass'),orb([-1.1,1.35,-0.66],0.24,'glass')
  ]}
};
const observatory = {
  name:'star_tide',display_zh:'星潮观测院',category:'building',materials,defs,
  camera:{width:576,height:576,azimuth_deg:28,elevation_deg:21,ortho_height:20.1,target:[0.22,5.98,0.35]},
  anchors:{entry:[0,0,6.5],clock:[0,12.55,0],left_tower:[-5.3,1,0]},
  parts:[
    {id:'terrace',children:[
      box([0,0.32,0],[14.9,0.64,9.9],'night',0.24),
      box([0,0.71,0],[14.5,0.19,9.5],'trim'),box([0,0.96,0],[14.3,0.36,9.4],'limestone'),
      {...box([-5.5,1.26,4.2],[3.0,0.38,0.44],'night'),repeat:{count:2,step:[11,0,0]}}
    ]},
    {id:'stairs',children:[
      ...Array.from({length:5},(_,i)=>box([0,(i+1)*0.114,6.35-0.43*i],[5.6,(i+1)*0.228,0.54],'limestone',0.04))
    ]},
    {id:'hall',children:[
      box([0,3.02,0],[8,3.82,6.67],'limestone',0.18),
      box([0,1.44,0],[8.43,0.62,6.94],'night'),
      box([0,4.88,0],[8.6,0.34,7.17],'trim'),
      {type:'roof',at:[0,5.62,0],size:[9.42,1.47,7.86],top:[6.15,4.9],mat:'jade'},
      box([0,5,0],[9.55,0.18,7.98],'night'),
      {...box([-3.5,3.01,3.32],[0.45,3.85,0.6],'night'),repeat:{count:6,step:[1.4,0,0]}},
      {rot_deg:[0,90,0],repeat:{count:2,turn_deg:[0,180,0]},children:[
        {...box([-2.4,3.14,4.02],[0.68,1.96,0.17],'night'),repeat:{count:5,step:[1.2,0,0]}},
        {...box([-2.4,3.14,4.13],[0.42,1.56,0.14],'glass'),repeat:{count:5,step:[1.2,0,0]}},
        box([0,2.03,4.08],[6.6,0.15,0.25],'trim')
      ]},
      {...box([-2.8,3.14,3.34],[0.58,1.8,0.17],'glass'),repeat:{count:5,step:[1.4,0,0]}}
    ]},
    {id:'portal',at:[0,1.15,3.9],children:[
      box([0,1.33,0],[3.64,2.64,1.68],'night'),
      {...drum(0,1.82,1.68,'night'),at:[0,2.6,0],rot_deg:[90,0,0]},
      box([0,1.08,0.86],[2.38,2.16,0.2],'trim'),
      {...drum(0,1.19,0.2,'trim'),at:[0,2.16,0.86],rot_deg:[90,0,0]},
      box([0,1.02,0.97],[1.91,2.07,0.18],'glass'),
      {...drum(0,0.96,0.18,'glass'),at:[0,2.02,0.97],rot_deg:[90,0,0]},
      {...box([-0.47,1.37,1.08],[0.09,2.6,0.1],'night',0.025),repeat:{count:3,step:[0.47,0,0]}},
      {type:'octahedron',at:[0,3.8,0.91],size:0.37,mat:'star'}
    ]},
    {id:'twin_towers',...use('lantern',[-5.52,1.14,-0.54],1.48),repeat:{count:2,step:[11.04,0,0]}},
    {id:'lamps',...use('lantern',[-3.25,1.14,4.21],0.46),repeat:{count:2,step:[6.5,0,0]}},
    {id:'dome',children:[
      drum(6.32,3.33,0.4,'night'),drum(6.6,3.16,0.23,'trim'),
      drum(7.25,2.99,1.26,'night'),wheel(16,box([0,7.27,2.97],[0.38,0.98,0.1],'glass',0.04)),
      drum(7.96,3.23,0.24,'trim'),
      {children:[oval([0,8,0],[3.14,2.94,3.14],'night'),
        wheel(5,ring([0,8,0],3.12,0.057,'trim',[90,0,0])),
        {...box([0,9.67,0],[7,3.4,7],'night'),op:'intersect'}]},
      ring([0,8.51,0],3.08,0.093,'trim'),drum(10.86,1.08,0.24,'trim'),drum(11.1,0.75,0.3,'night')
    ]},
    {id:'astrolabe',...use('orrery',[0,12.55,0],0.93)}
  ]
};

const fin = (a,b,c,mat,half_thickness=0.09)=>({type:'membrane_tri',a,b,c,mat,half_thickness});
const whale = {
  name:'lantern_whale',display_zh:'驮灯鲸',category:'creature',grounded:false,materials,
  defs:{...defs,
    fluke:{children:[
      fin([9.5,3.6,0],[11.7,4.55,0.56],[12.9,5.7,4.1],'blue',0.17),
      fin([9.6,3.65,0],[12.9,5.7,4.1],[10.3,4.18,2.97],'jade',0.12),
      line([10.3,4.18,2.97],[12.9,5.7,4.1],0.16,0.05,'trim')
    ]},
    wing:{children:[
      oval([1.13,-1.56,3.28],[2.65,0.33,0.86],'blue',[-19,-30,-21]),
      fin([-1.05,-0.67,2.14],[3.1,-2.04,3.45],[6.35,-3.34,5.68],'jade',0.14),
      fin([-1.05,-0.67,2.14],[6.35,-3.34,5.68],[1.23,-2.16,4.68],'blue',0.15),
      line([1.23,-2.16,4.68],[6.35,-3.34,5.68],0.095,0.07,'trim'),
      line([-1.05,-0.67,2.14],[1.23,-2.16,4.68],0.09,0.095,'trim')
    ]}
  },
  camera:{width:768,height:448,azimuth_deg:-22,elevation_deg:12,ortho_height:15.8,target:[1.88,1.15,0]},
  anchors:{seat:[-1,2.86,0],eye:[-5.64,0.26,2.897],tail:[9.9,3.8,0]},
  parts:[
    {id:'body',children:[
      oval([-2.1,0,0],[6.9,2.84,3.04],'blue'),
      {...oval([-5.1,0.24,0],[4.65,2.49,2.88],'blue'),op:'smin',k:0.64},
      {...line([1,0,0],[7.95,1.28,0],2.25,0.76,'blue'),op:'smin',k:1.08},
      {...line([7.06,1.16,0],[10.5,4.05,0],0.93,0.42,'blue'),op:'smin',k:0.85}
    ]},
    {id:'throat',...oval([-3.83,-1.19,0],[5.96,1.95,2.893],'pearl',[0,0,-3])},
    {id:'smile',children:[
      line([-9.64,-0.36,0],[-8.74,-0.38,1.92],0.083,0.075,'ink'),
      line([-8.74,-0.38,1.92],[-7.65,-0.44,2.48],0.075,0.06,'ink'),
      line([-7.65,-0.44,2.48],[-5.86,-0.36,2.68],0.06,0.046,'ink')
    ]},
    {id:'eyes',children:[1,-1].flatMap(side=>[
      oval([-5.64,0.26,2.84*side],[0.58,0.57,0.22],'trim'),
      oval([-5.64,0.26,2.897*side],[0.46,0.46,0.24],'ink'),
      orb([-5.79,0.38,3.087*side],0.108,'star'),
      orb([-5.48,0.09,3.11*side],0.049,'pearl')
    ])},
    {id:'fins',rot_deg:[0,-90,0],mirror_x:true,children:[
      {...use('wing',[0,0,0]),rot_deg:[0,90,0]}
    ]},
    {id:'tail',children:[use('fluke',[0,0,0]),
      fin([9.5,3.6,0],[11.7,4.55,-0.56],[12.9,5.7,-4.1],'blue',0.17),
      fin([9.6,3.65,0],[12.9,5.7,-4.1],[10.3,4.18,-2.97],'jade',0.12),
      line([10.3,4.18,-2.97],[12.9,5.7,-4.1],0.16,0.05,'trim')]},
    {id:'constellation',children:[[-7.2,1.4,2.2],[-6.58,1.94,1.84],[-5.75,1.62,2.44],[-4.85,1.95,2.11],[-4.22,1.43,2.59],[3.44,0.93,1.78],[4.45,1.33,1.39],[5.42,1.31,1.21],[6.41,1.27,1.04]].map((p,i)=>orb(p,i%3===0?0.19:0.13,'star'))},
    {id:'harness',children:[
      ring([-1.94,0,0],3.06,0.106,'trim',[0,0,90]),ring([-1.55,0,0],3.08,0.063,'trim',[0,0,90]),
      ring([6.38,0.99,0],1.13,0.089,'trim',[0,0,102]),
      box([-0.93,2.54,0],[7.07,0.43,3.27],'night',0.2),box([-0.93,2.78,0],[7.29,0.16,3.37],'trim')
    ]},
    {id:'pendants',children:[
      line([-1.75,-2.51,1.77],[-1.75,-3.96,1.77],0.038,0.038,'trim'),
      {type:'octahedron',at:[-1.75,-4.04,1.77],size:0.42,mat:'star'},
      ring([-1.75,-4.04,1.77],0.5,0.05,'trim',[90,0,0]),
      line([-1.75,-4.52,1.77],[-1.75,-4.91,1.77],0.048,0.022,'trim'),
      orb([-1.75,-4.95,1.77],0.096,'glass')
    ]},
    {id:'village',children:[
      use('lantern',[-0.88,2.89,0],1.14),use('lantern',[1.38,2.89,0.16],0.68),use('lantern',[-3.23,2.89,0.02],0.58),
      {...box([-4.32,3.15,1.52],[0.13,0.55,0.14],'trim'),repeat:{count:13,step:[0.56,0,0]}},
      box([-0.96,3.45,1.52],[6.86,0.11,0.12],'trim',0.035)
    ]},
    {id:'navigator',...use('orrery',[1.49,5.87,0.16],0.48)}
  ]
};
const subject=process.argv[2] || 'observatory';
const model={observatory,whale}[subject];
if(!model) throw Error('Choose observatory or whale');
console.log(JSON.stringify(model,null,2));
