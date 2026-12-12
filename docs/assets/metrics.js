'use strict';
// Presets are native GlassMetrics snapshots. For free dragging, project the
// face-forward render using the same signed angles and 1100-DIP focal length.
(() => {
  const demo = document.querySelector('.gm-demo');
  const modes = [...demo.querySelectorAll('[data-angle]')];
  const angles = {
    inward: i => [(1-i)*32, i===1 ? 0 : -10],
    front: () => [0,0],
    left: () => [-26,8],
    right: () => [26,8]
  };
  const select = mode => modes.forEach(b => b.setAttribute('aria-pressed', String(b.dataset.angle === mode)));
  const panels = [...demo.querySelectorAll('.gm-panel')].map((panel, i) => {
    const image = panel.querySelector('img');
    const name = panel.dataset.metric;
    const src = mode => 'assets/metrics/'+name+'-'+mode+'.png';
    const face = new Image();
    face.src = src('front');
    let [yaw, pitch] = angles.inward(i);
    let drag = null;
    let custom = false;
    panel.tabIndex = 0;
    panel.setAttribute('role','group');
    panel.setAttribute('aria-roledescription','rotatable panel');
    panel.setAttribute('aria-describedby','gm-hint');
    panel.title = 'Drag to turn. Double-click or press Home to face forward.';
    function label(){
      panel.setAttribute('aria-label',name+', '+(yaw===0 && pitch===0 ? 'facing forward' :
        Math.abs(Math.round(yaw))+' degrees '+(yaw<0?'left':'right')+', '+
        Math.abs(Math.round(pitch))+' degrees '+(pitch<0?'up':'down')));
    }
    function draw(){
      if (!custom) return;
      const focal = panel.clientWidth * 2.02 * 1100 * 1.6 / image.naturalWidth;
      if (Number.isFinite(focal)) image.style.transform =
        'perspective('+focal+'px) rotateX('+(-pitch)+'deg) rotateY('+yaw+'deg)';
    }
    function rotate(x,y){
      yaw = Math.max(-62,Math.min(62,x));
      pitch = Math.max(-40,Math.min(40,y));
      if (!custom) {
        custom = true;
        image.src = face.src;
        select(null);
      }
      draw();
    }
    function preset(mode){
      drag = null;
      custom = false;
      [yaw,pitch] = angles[mode](i);
      image.style.transform = '';
      image.src = src(mode);
      label();
    }
    image.addEventListener('load',draw);
    new ResizeObserver(draw).observe(panel);
    panel.addEventListener('pointerdown',e=>{
      if (!e.isPrimary || e.button!==0 || drag) return;
      panel.setPointerCapture(e.pointerId);
      drag = {id:e.pointerId,x:e.clientX,y:e.clientY,yaw,pitch};
    });
    panel.addEventListener('pointermove',e=>{
      if (!drag || drag.id!==e.pointerId) return;
      const dx = e.clientX-drag.x, dy = e.clientY-drag.y;
      if (Math.hypot(dx,dy)<3 && !drag.started) return;
      drag.started = true;
      const gain = 150/panel.clientWidth;
      rotate(drag.yaw + dx*gain,drag.pitch + dy*gain);
    });
    panel.addEventListener('lostpointercapture',()=>{drag=null;label()});
    function reset(){ preset('front'); select(null); }
    panel.addEventListener('dblclick',reset);
    panel.addEventListener('keydown',e=>{
      if (e.altKey || e.metaKey || e.ctrlKey) return;
      const delta = {ArrowLeft:[-5,0],ArrowRight:[5,0],ArrowUp:[0,-5],ArrowDown:[0,5]}[e.key];
      if (e.key==='Home') reset();
      else if (delta) {rotate(yaw+delta[0],pitch+delta[1]);label()}
      else return;
      e.preventDefault();
    });
    label();
    return preset;
  });
  modes.forEach(b=>b.addEventListener('click',()=>{
    const mode = b.dataset.angle;
    panels.forEach(apply=>apply(mode));
    select(mode);
  }));
  demo.querySelector('.gm-tools').hidden=false;
})();
