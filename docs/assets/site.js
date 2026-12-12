'use strict';
const find = selector => document.querySelector(selector);
function choices(group, action) {
  if (!group) return;
  group.hidden=false;
  const buttons=group.querySelectorAll('button');
  buttons.forEach(button=>button.addEventListener('click',()=>{
    buttons.forEach(other=>other.setAttribute('aria-pressed', String(other===button)));
    action(button.dataset);
  }));
}
const views={
  full:[1,0,0,'SLATE pairs a top taskbar with a glass dock and a dark, layered wallpaper. GlassMetrics shows total system usage.'],
  menu:[1.55,0,0,'Open the LiteStep menu for Programs, recently used apps, places and media controls. Session actions sit at the bottom.'],
  frame:[3,85,13,'Optional SLATE frames use steel, blue and brass caption buttons. Supported Explorer and Notepad windows keep their own tabs.'],
  metrics:[1.85,100,6,'GlassMetrics shows total CPU, memory and disk activity across the whole computer, including other applications.'],
  dock:[2.15,50,100,'The optional Obsidian SLATE dock runs in Rainmeter and leaves room for the taskbar at the top.']
};
choices(find('.views'), ({view})=>{
  const [scale,x,y,caption]=views[view];
  const image=find('#display img');
  image.style.transform='translate('+((1-scale)*x)+'%, '+((1-scale)*y)+'%) scale('+scale+')';
  image.style.transformOrigin='0 0';
  find('#caption').textContent=caption;
});
choices(find('.design-options'),({design})=>{
  find('#choice').textContent='ApplicationsStyle Metal\nApplicationsButtonDesign '+design;
});
if(find('#filter')) {
  const terms=JSON.parse(find('#terms').textContent);
  const field=find('#filter input');
  find('#filter').hidden=false;
  function filter(){
    const query=field.value.trim().toLowerCase().split(/\s+/);
    let count=0;
    document.querySelectorAll('#library section').forEach(section=>{
      let shown=0;
      section.querySelectorAll('.row').forEach(link=>{
        const key=link.getAttribute('href').split('.')[0];
        const text=section.querySelector('h2').textContent.toLowerCase()+' '+link.textContent.toLowerCase()+' '+terms[key];
        link.hidden=!query.every(word=>text.includes(word));
        if(!link.hidden) shown++;
      });
      section.hidden=!shown;
      count+=shown;
    });
    find('#result').textContent=!field.value?'':count?count+' matching document'+(count===1?'':'s'):'No documents found. Try “clock”, “preview” or “recovery”.';
  }
  field.addEventListener('input',filter);
  window.addEventListener('pageshow',filter);
}

