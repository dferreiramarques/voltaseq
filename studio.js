/* Progressive enhancement of the original sequencer; no replacement audio/MIDI engine. */
(() => {
  'use strict';
  const seq = window.seq;
  const $ = id => document.getElementById(id);
  const svg = (body, cls = '') => `<svg class="${cls}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${body}</svg>`;
  const add = (parent, tag, cls, html) => { const e = document.createElement(tag); e.className = cls; if (html) e.innerHTML = html; parent.append(e); return e; };
  document.title = 'VoltaSeq — Studio';
  document.documentElement.lang = 'en';
  document.querySelector('.header h1').innerHTML = svg('<path d="M3 6l5 12h3L6 6zM12 6l5 12h3L15 6z"/>','logo') + 'voltaseq<span class="brand-dot">.</span>';
  const productHome=document.createElement('a');productHome.href='index.html';productHome.setAttribute('aria-label','VoltaSeq product page');
  const brandHeading=document.querySelector('.header h1');while(brandHeading.firstChild)productHome.append(brandHeading.firstChild);brandHeading.append(productHome);
  const header = document.querySelector('.header-right');
  const themeButton=add(header,'button','studio-theme-toggle');themeButton.id='studioThemeToggle';themeButton.type='button';
  const sun='<path d="M12 3v2m0 14v2m9-9h-2M5 12H3m15.36 6.36-1.41-1.41M7.05 7.05 5.64 5.64m12.72 0-1.41 1.41M7.05 16.95l-1.41 1.41"/><circle cx="12" cy="12" r="4"/>';
  const moon='<path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79Z"/>';
  function paintTheme(){const light=document.documentElement.dataset.studioTheme==='light';themeButton.innerHTML=svg(light?moon:sun);themeButton.setAttribute('aria-label',light?'Switch to dark theme':'Switch to light theme');themeButton.title=light?'Dark mode':'Light mode';themeButton.setAttribute('aria-pressed',String(light));}
  themeButton.onclick=()=>{const next=document.documentElement.dataset.studioTheme==='light'?'dark':'light';document.documentElement.dataset.studioTheme=next;try{localStorage.setItem('voltaseq-studio-theme',next);}catch{}paintTheme();};paintTheme();
  const session = document.createElement('div'); session.className = 'session-name';
  session.innerHTML = '<i></i><span id="sessionName">Untitled session</span>';
  header.prepend(session);
  $('saveBtn').className = 'quiet'; $('loadBtn').className = 'quiet';
  $('saveBtn').textContent = 'Save project'; $('loadBtn').textContent = 'Open';
  const transport = document.createElement('div'); transport.className = 'global-transport';
  document.querySelector('.header').after(transport);
  transport.append(document.querySelector('.transport-btns'));
  transport.append($('posDisplay'));
  const fields = add(transport, 'div', 'transport-values');
  for (const [id, label] of [['bpm','Tempo'],['loopBarsInput','Bars']]) {
    const f = add(fields, 'div', 'transport-field');
    const l = add(f, 'label', '', label); l.htmlFor = id; f.append($(id));
  }
  add(fields, 'span', 'transport-field time-signature', '4 / 4');
  const tail = add(transport, 'div', 'transport-tail');
  const focus = add(tail, 'button', 'quiet', 'Focus editor'); focus.setAttribute('aria-pressed','false');
  focus.onclick = () => { const on = document.body.classList.toggle('focus-mode'); focus.setAttribute('aria-pressed',String(on)); focus.textContent = on ? 'Show inspector' : 'Focus editor'; };
  const density = add(tail, 'button', 'quiet', 'Density: Compact');
  let comfortable = false; try { comfortable = localStorage.getItem('voltaseq-density') === 'comfortable'; } catch {}
  const setDensity = () => { document.body.dataset.density = comfortable ? 'comfortable' : 'compact'; density.textContent = 'Density: ' + (comfortable ? 'Comfortable' : 'Compact'); density.setAttribute('aria-pressed',String(comfortable)); };
  density.onclick = () => { comfortable = !comfortable; setDensity(); try { localStorage.setItem('voltaseq-density', document.body.dataset.density); } catch {} }; setDensity();
  // A full-height inspector makes the note editor the primary work surface.
  const inspector = document.querySelector('.bottom-row');
  document.querySelector('.panel-transport .section-title').textContent = 'Recording';
  const recCols = document.querySelectorAll('.panel-transport .details-col');
  recCols[0].remove(); // Its controls have been moved into the global transport.
  document.querySelector('.panel-details .section-title').textContent = 'Track inspector';
  const editorHeading = document.createElement('div'); editorHeading.className = 'editor-heading';
  editorHeading.innerHTML = '<i class="editor-track-dot"></i><strong id="editorTrackName"></strong><span class="editor-type" id="editorType">Piano roll</span><span class="loop-summary" id="loopSummary"></span>';
  document.querySelector('.editor').prepend(editorHeading);
  const count = document.createElement('span'); count.className = 'track-count'; count.id = 'trackCount';
  document.querySelector('.tracks-head .section-title').after(count);
  const sidebarFooter = add(document.querySelector('.sidebar'), 'div', 'sidebar-footer', '<div class="eyebrow">A small idea. On repeat.</div><p>Draw notes, connect your instruments and find the next loop.</p>');
  const demo = add(sidebarFooter,'button','', 'Load demo session'); demo.id = 'loadDemo';
  add(sidebarFooter,'div','shortcut','<span>Play / stop</span><kbd>Space</kbd>');
  add(sidebarFooter,'div','shortcut','<span>Draw / erase</span><span><kbd>P</kbd> <kbd>E</kbd></span>');
  const footerVersion = document.querySelector('.status-bar > div:last-child'); footerVersion.className = 'footer-version'; footerVersion.removeAttribute('style'); footerVersion.textContent = 'VOLTASEQ / STUDIO 3.0';
  add(document.querySelector('.status-bar'),'span','status-hint','Shift + drag to select · Ctrl + Z to undo');
  document.querySelector('.vel-label').textContent = 'VEL';
  const perf = document.createElement('section'); perf.className = 'performance-panel';
  perf.innerHTML = '<div class="eyebrow">Performance</div><div class="performance-row"></div><p class="inspector-note">Drag to adjust · Shift for precision<br>Double-click to reset · Arrow keys to step</p>';
  inspector.insertBefore(perf, document.querySelector('.panel-transport'));
  function rotary(parent, label, min, max, initial, onChange, format) {
    const r = add(parent,'div','rotary');
    const el = document.createElementNS('http://www.w3.org/2000/svg','svg'); el.setAttribute('viewBox','0 0 56 56'); el.setAttribute('role','slider'); el.setAttribute('tabindex','0'); el.setAttribute('aria-label',label); el.setAttribute('aria-valuemin',min); el.setAttribute('aria-valuemax',max);
    el.innerHTML = '<path class="arc-bg" d="M12.44 43.56 A22 22 0 1 1 43.56 43.56"/><path class="arc-on"/><circle class="dial" cx="28" cy="28" r="15"/><line class="needle" x1="28" y1="28" x2="28" y2="17"/>';
    r.append(el); const output = add(r,'output',''); add(r,'span','rotary-label',label);
    let value = initial, drag = null;
    function paint(v) {
      value = Math.round(Math.max(min,Math.min(max,v)));
      const ratio = (value-min)/(max-min), angle = (-225 + ratio*270)*Math.PI/180;
      const x = 28+22*Math.cos(angle), y = 28+22*Math.sin(angle);
      el.querySelector('.arc-on').setAttribute('d',ratio > 0 ? `M12.44 43.56 A22 22 0 ${ratio > 2/3 ? 1:0} 1 ${x} ${y}` : '');
      el.querySelector('.needle').setAttribute('transform',`rotate(${-135+ratio*270} 28 28)`);
      output.textContent = format(value); el.setAttribute('aria-valuenow',value); el.setAttribute('aria-valuetext',format(value));
    }
    function change(v) { paint(v); onChange(value); }
    el.onpointerdown = e => { if(e.button!==0)return; e.preventDefault(); el.focus(); el.setPointerCapture(e.pointerId); drag={y:e.clientY,v:value,fine:e.shiftKey}; };
    el.onpointermove = e => { if(!drag)return; if(drag.fine!==e.shiftKey){drag={y:e.clientY,v:value,fine:e.shiftKey};} change(drag.v+(drag.y-e.clientY)*(drag.fine?.15:.75)); };
    el.onpointerup = el.onpointercancel = () => { drag=null; };
    el.ondblclick = () => change(initial);
    el.onkeydown = e => { const step=e.shiftKey?1:2; let next; if(['ArrowUp','ArrowRight'].includes(e.key))next=value+step; if(['ArrowDown','ArrowLeft'].includes(e.key))next=value-step; if(e.key==='Home')next=min; if(e.key==='End')next=max; if(next!==undefined){e.preventDefault();e.stopPropagation();change(next);} };
    el.addEventListener('wheel',e=>{e.preventDefault();change(value+(e.deltaY<0?1:-1));},{passive:false});
    paint(value); return {set:paint};
  }
  const velocity = rotary(perf.querySelector('.performance-row'),'Note velocity',1,127,100,v=>{if(seq.active){seq.active.velocity=v;$('trkVel').value=v;}},v=>String(v));
  rotary(perf.querySelector('.performance-row'),'Preview level',0,100,35,v=>{if(seq.master)seq.master.gain.setTargetAtTime(v/100,seq.audio.currentTime,.02);},v=>v+'%');
  // Non-modal empty-state help; it does not capture clicks across the roll.
  const empty = add(document.querySelector('.edit-main'),'div','empty-roll','<div class="eyebrow" style="margin-bottom:10px">Your next loop starts here</div><h2>Make a little space for sound.</h2><p>Click the grid to draw a note, or start with a four-track idea you can take apart.</p><button class="primary" id="emptyDemo">Try the demo</button><button class="quiet" id="dismissEmpty">Start blank</button>');
  document.querySelector('.edit-main').style.position='relative';
  let dismissed = false; $('dismissEmpty').onclick=()=>{dismissed=true;empty.hidden=true;};
  const reorderHint = add(document.body,'span','sr-only','Drag to reorder tracks. Or focus the handle and press Alt + Up or Down. Escape cancels a drag.');
  reorderHint.id='trackReorderHint';
  const reorderStatus=add(document.body,'span','sr-only');reorderStatus.setAttribute('role','status');
  function moveTrack(id,targetId,after) {
    const track=seq.tracks.find(t=>t.id===id);
    if(!track||id===targetId)return false;
    const next=seq.tracks.filter(t=>t.id!==id);
    const target=next.findIndex(t=>t.id===targetId);if(target<0)return false;
    next.splice(target+(after?1:0),0,track);
    if(next.every((t,i)=>t===seq.tracks[i]))return false;
    seq.pushUndo();seq.tracks=next;seq.renderTracks();seq.updateStatus();
    reorderStatus.textContent=`${track.name} moved to position ${next.indexOf(track)+1} of ${next.length}.`;
    $('tracksList').querySelector(`[data-track-id="${id}"] .track-grip`)?.focus({preventScroll:true});
    return true;
  }
  function bindTrackDrag(handle,item,trk) {
    handle.addEventListener('click',e=>e.stopPropagation());
    handle.addEventListener('keydown',e=>{
      if(e.altKey&&['ArrowUp','ArrowDown'].includes(e.key)){
        e.preventDefault();e.stopPropagation();
        const i=seq.tracks.findIndex(t=>t.id===trk.id),d=e.key==='ArrowUp'?-1:1,target=seq.tracks[i+d];
        if(target)moveTrack(trk.id,target.id,d>0);
      }
    });
    handle.addEventListener('pointerdown',e=>{
      if(e.button!==0)return;e.preventDefault();e.stopPropagation();handle.focus();handle.setPointerCapture(e.pointerId);
      const x=e.clientX,y=e.clientY,pointerId=e.pointerId;
      let dragging=false,targetId=null,after=false,lastY=y,lastX=x,frame=0;
      const sidebar=document.querySelector('.sidebar');
      const clearMarks=()=> $('tracksList').querySelectorAll('.drop-before,.drop-after').forEach(el=>el.classList.remove('drop-before','drop-after'));
      const locate=()=>{
        clearMarks();targetId=null;
        const bounds=sidebar.getBoundingClientRect();if(lastY<bounds.top||lastY>bounds.bottom||lastX<bounds.left||lastX>bounds.right)return;
        const rows=[...$('tracksList').children].filter(row=>Number(row.dataset.trackId)!==trk.id);
        if(!rows.length)return;
        const row=rows.find(row=>lastY<row.getBoundingClientRect().bottom)||rows.at(-1);
        const rect=row.getBoundingClientRect();after=lastY>rect.top+rect.height/2;targetId=Number(row.dataset.trackId);
        row.classList.add(after?'drop-after':'drop-before');
      };
      const autoScroll=()=>{
        if(!dragging)return;
        const bounds=sidebar.getBoundingClientRect();
        const dy=lastX<bounds.left||lastX>bounds.right?0:lastY<bounds.top+35?-7:lastY>bounds.bottom-35?7:0;
        if(dy){sidebar.scrollTop+=dy;locate();}
        frame=requestAnimationFrame(autoScroll);
      };
      const move=ev=>{
        if(ev.pointerId!==pointerId)return;lastY=ev.clientY;lastX=ev.clientX;
        if(!dragging&&Math.hypot(ev.clientX-x,ev.clientY-y)<5)return;
        if(!dragging){dragging=true;item.classList.add('dragging');document.body.classList.add('track-reordering');frame=requestAnimationFrame(autoScroll);}
        const bounds=sidebar.getBoundingClientRect();
        if(ev.clientX<bounds.left||ev.clientX>bounds.right){clearMarks();targetId=null;return;}
        locate();
      };
      const finish=commit=>{
        cancelAnimationFrame(frame);window.removeEventListener('pointermove',move);window.removeEventListener('pointerup',up);window.removeEventListener('pointercancel',cancel);window.removeEventListener('keydown',key,true);
        if(handle.hasPointerCapture(pointerId))handle.releasePointerCapture(pointerId);
        clearMarks();item.classList.remove('dragging');document.body.classList.remove('track-reordering');
        if(commit&&dragging&&targetId!==null)moveTrack(trk.id,targetId,after);
      };
      const up=ev=>{if(ev.pointerId===pointerId)finish(true);};
      const cancel=ev=>{if(ev.pointerId===pointerId)finish(false);};
      const key=ev=>{if(ev.key==='Escape'){ev.preventDefault();ev.stopPropagation();finish(false);}};
      window.addEventListener('pointermove',move);window.addEventListener('pointerup',up);window.addEventListener('pointercancel',cancel);window.addEventListener('keydown',key,true);
    });
  }
  const origRenderTracks = seq.renderTracks.bind(seq);
  seq.renderTracks = function() {
    origRenderTracks();
    const items = [...$('tracksList').children];
    items.forEach((item,i)=>{
      const trk=seq.tracks[i]; item.style.setProperty('--track-color',trk.color);item.dataset.trackId=trk.id;
      const grip=add(item,'button','track-grip','⠿');grip.type='button';grip.setAttribute('aria-label','Move '+trk.name);grip.setAttribute('aria-describedby','trackReorderHint');grip.title='Drag to reorder · Alt + ↑ / ↓';bindTrackDrag(grip,item,trk);
      item.setAttribute('tabindex','0'); item.setAttribute('role','button'); item.setAttribute('aria-label',`${trk.name}, ${seq.prof(trk).name}, ${trk.notes.length} notes`); item.setAttribute('aria-pressed',String(trk.id===seq.activeId));
      item.addEventListener('keydown',e=>{if(e.target!==item)return;if(e.key==='Enter'||e.key===' '){e.preventDefault();e.stopPropagation();seq.selectTrack(trk.id);}});
      const mute=item.querySelector('.track-mute');mute.setAttribute('aria-label',(trk.muted?'Unmute ':'Mute ')+trk.name);mute.setAttribute('aria-pressed',String(trk.muted));
      const spark=document.createElementNS('http://www.w3.org/2000/svg','svg');spark.setAttribute('viewBox','0 0 150 16');spark.classList.add('track-spark');spark.setAttribute('aria-hidden','true');
      for(const n of trk.notes.slice(0,256)){const rect=document.createElementNS('http://www.w3.org/2000/svg','rect');rect.setAttribute('x',150*n.startBeat/seq.loopBeats());rect.setAttribute('y',Math.max(0,Math.min(13,14-(n.note%24)/2)));rect.setAttribute('width',Math.max(1,150*n.durBeats/seq.loopBeats()));rect.setAttribute('height',2);rect.setAttribute('fill',trk.color);spark.append(rect);}
      item.querySelector('.track-meta').append(spark);
    });
    $('trackCount').textContent=String(seq.tracks.length).padStart(2,'0');
  };
  const origStatus = seq.updateStatus.bind(seq);
  seq.updateStatus=function(){origStatus(); const t=seq.active;if(!t)return; $('editorTrackName').textContent=t.name;$('editorType').textContent=(seq.prof(t).editor==='custom'||t.view==='sound')?seq.prof(t).name:'Piano roll';$('loopSummary').textContent=`${seq.loopBars} bars · ${t.notes.length} notes`;document.documentElement.style.setProperty('--track-color',t.color);velocity.set(t.velocity);empty.hidden=dismissed||t.notes.length>0||!$('instPanel').hidden;};
  const origMount=seq.mountEditor.bind(seq);seq.mountEditor=function(){origMount();seq.updateStatus();const z=document.querySelector('.zoom-group');if(z)z.hidden=!$('instPanel').hidden;};
  $('trkVel').addEventListener('change',()=>velocity.set(seq.active.velocity));
  const origLoad=seq.applyProjectFile.bind(seq);seq.applyProjectFile=async function(file){await origLoad(file);if(file)$('sessionName').textContent=file.name.replace(/\.zip$/i,'');};
  function loadDemo() {
    seq.stop();seq.pushUndo();
    const colors=['#b7ed82','#7dc9dd','#c0a0e9','#e9bb6c'];
    const names=['Low orbit','Glass memory','Small movements','Afterimage'];
    seq.tracks=names.map((name,i)=>({...seq.newTrack(i+1),name,color:colors[i],channel:i}));
    seq.loopBars=4;$('loopBarsInput').value=4;
    const note=(t,p,b,d,v)=>t.notes.push({_id:seq.newNoteId(),note:p,startBeat:b,durBeats:d,velocity:v});
    const bass=[36,36,43,39,36,46,43,39];
    for(let i=0;i<32;i++)note(seq.tracks[0],bass[i%8],i*.5,i%4===3?.42:.24,80+(i%4)*9);
    for(let b=0;b<4;b++)for(const p of [[60,63,67],[58,62,65],[56,60,63],[58,62,67]][b])note(seq.tracks[1],p,b*4+.25,2.75,55+b*4);
    for(let i=0;i<32;i++)note(seq.tracks[2],[72,79,75,82,79,75,70,74][i%8],i*.5+.25,.18,46+(i%5)*7);
    for(let i=0;i<8;i++)note(seq.tracks[3],[67,70,63,65][i%4],i*2+1.5,.7,45+i*3);
    seq.activeId=1;seq.selected.clear();seq.rebuildTimeline();seq.selectTrack(1);seq.renderTracks();
    $('sessionName').textContent='Low orbit / Demo session';dismissed=true;empty.hidden=true;
    document.querySelector('.sidebar-footer p').textContent='Four voices, one loop. Switch tracks, edit the notes or add your own instrument.';
    $('loadDemo').textContent='Reload demo session';
    seq.toast('Demo loaded · Space to play · Ctrl+Z to restore your tracks');
    fitTimeline();centerRoll(41);
  }
  function centerRoll(pitch){ const roll=$('roll');roll.scrollTop=Math.max(0,(127-pitch)*14-roll.clientHeight/2);roll.dispatchEvent(new Event('scroll')); }
  demo.onclick=loadDemo;$('emptyDemo').onclick=loadDemo;
  seq.renderTracks();seq.updateStatus();seq.syncTrackOptions();
  // Labels retain the original IDs and event handlers, keeping project compatibility.
  document.querySelectorAll('.ctrl').forEach(ctrl=>{const input=ctrl.querySelector('input,select');const label=ctrl.querySelector('.ctrl-label');if(input&&label){const l=document.createElement('label');l.className=label.className;l.textContent=label.textContent;l.htmlFor=input.id;label.replaceWith(l);}});
  const zoomGroup=document.createElement('div');zoomGroup.className='tb-group zoom-group';
  const zoomOut=add(zoomGroup,'button','quiet','−');zoomOut.setAttribute('aria-label','Zoom out timeline');
  const zoomFit=add(zoomGroup,'button','quiet','Fit');zoomFit.setAttribute('aria-label','Fit loop to editor');
  const zoomIn=add(zoomGroup,'button','quiet','+');zoomIn.setAttribute('aria-label','Zoom in timeline');
  document.querySelector('.toolbar').insertBefore(zoomGroup,document.querySelector('.toolbar > div[style]'));
  function zoomTo(px){PX_BEAT=Math.max(12,Math.min(180,px));seq.buildRuler();seq.sizeRoll();seq.renderRoll();seq.renderAddBars();}
  function fitTimeline(){zoomTo(($('roll').clientWidth-24)/seq.loopBeats());$('roll').scrollLeft=0;}
  zoomOut.onclick=()=>zoomTo(PX_BEAT/1.25);zoomIn.onclick=()=>zoomTo(PX_BEAT*1.25);zoomFit.onclick=fitTimeline;
  document.addEventListener('keydown',e=>{if(!e.target.closest('.rotary'))return;if(e.code==='Space'){e.preventDefault();e.stopPropagation();}},true);
  requestAnimationFrame(()=>{if(new URLSearchParams(location.search).has('demo'))loadDemo();else {fitTimeline();centerRoll(60);}});
})();
