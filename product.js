/* Theme behaviour shared visually with the Kerf product family. */
(() => {
  const icon=document.getElementById('themeIcon'),button=document.getElementById('themeToggle');
  const moon='M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79Z';
  const sun='M12 3v2m0 14v2m9-9h-2M5 12H3m15.36 6.36-1.41-1.41M7.05 7.05 5.64 5.64m12.72 0-1.41 1.41M7.05 16.95l-1.41 1.41';
  function paint(){const dark=document.documentElement.dataset.theme!=='light';icon.innerHTML=dark?`<path d="${sun}"/><circle cx="12" cy="12" r="4"/>`:`<path d="${moon}"/>`;button.setAttribute('aria-label',dark?'Switch to light theme':'Switch to dark theme');}
  button.addEventListener('click',()=>{const next=document.documentElement.dataset.theme==='dark'?'light':'dark';document.documentElement.dataset.theme=next;try{localStorage.setItem('voltaseq-product-theme',next);}catch{}paint();});paint();
})();
