/* Volta UI — dependency-free parameter control. MIT. No MIDI/audio side effects. */
(() => {
  'use strict';
  function createRotary(parent,{label='Parameter',min=0,max=100,value=min,defaultValue=value,step=1,format=String,onChange=()=>{}}={}) {
    if(!parent||!Number.isFinite(min)||!Number.isFinite(max)||max<=min||!Number.isFinite(step)||step<=0)throw new TypeError('A parent, finite min < max, and positive step are required.');
    const root=document.createElement('div');root.className='rotary';
    const dial=document.createElementNS('http://www.w3.org/2000/svg','svg');
    dial.setAttribute('viewBox','0 0 56 56');dial.setAttribute('role','slider');dial.setAttribute('tabindex','0');dial.setAttribute('aria-label',label);dial.setAttribute('aria-valuemin',min);dial.setAttribute('aria-valuemax',max);
    dial.innerHTML='<path class="arc-bg" d="M12.44 43.56 A22 22 0 1 1 43.56 43.56"/><path class="arc-on"/><circle class="dial" cx="28" cy="28" r="15"/><line class="needle" x1="28" y1="28" x2="28" y2="17"/>';
    const output=document.createElement('output'),caption=document.createElement('span');caption.className='rotary-label';caption.textContent=label;root.append(dial,output,caption);parent.append(root);
    let current=min,drag=null;
    const events=new AbortController(),opts={signal:events.signal};
    function setValue(next,{emit=false}={}) {
      if(!Number.isFinite(Number(next)))return;
      current=Math.max(min,Math.min(max,min+Math.round((Number(next)-min)/step)*step));
      current=Number(current.toPrecision(12));
      const q=(current-min)/(max-min),a=(-225+q*270)*Math.PI/180;
      dial.querySelector('.arc-on').setAttribute('d',q?`M12.44 43.56 A22 22 0 ${q>2/3?1:0} 1 ${28+22*Math.cos(a)} ${28+22*Math.sin(a)}`:'');
      dial.querySelector('.needle').setAttribute('transform',`rotate(${-135+270*q} 28 28)`);
      output.textContent=format(current);dial.setAttribute('aria-valuenow',current);dial.setAttribute('aria-valuetext',format(current));
      if(emit)onChange(current);
    }
    const change=v=>setValue(v,{emit:true});
    dial.addEventListener('pointerdown',e=>{if(e.button!==0)return;e.preventDefault();dial.focus();dial.setPointerCapture(e.pointerId);drag={y:e.clientY,v:current,fine:e.shiftKey};},opts);
    dial.addEventListener('pointermove',e=>{if(!drag)return;if(drag.fine!==e.shiftKey)drag={y:e.clientY,v:current,fine:e.shiftKey};change(drag.v+(drag.y-e.clientY)*(max-min)/170*(drag.fine?.2:1));},opts);
    for(const name of ['pointerup','pointercancel','lostpointercapture'])dial.addEventListener(name,()=>drag=null,opts);
    dial.addEventListener('dblclick',()=>change(defaultValue),opts);
    dial.addEventListener('keydown',e=>{const d={ArrowUp:1,ArrowRight:1,ArrowDown:-1,ArrowLeft:-1}[e.key];if(d||e.key==='Home'||e.key==='End'){e.preventDefault();e.stopPropagation();change(e.key==='Home'?min:e.key==='End'?max:current+d*step*(e.shiftKey?1:2));}},opts);
    dial.addEventListener('wheel',e=>{e.preventDefault();change(current+(e.deltaY<0?step:-step));},{...opts,passive:false});
    setValue(value);
    return {element:root,setValue,getValue:()=>current,destroy:()=>{events.abort();root.remove();}};
  }
  window.VoltaUI=Object.assign(window.VoltaUI||{},{createRotary});
})();
