// Runs in the page's head, before anything is painted, so a visitor who chose
// the light theme (or whose system prefers it) never sees the dark one first.
// It is a plain file because the page's policy allows no inline script.
(function () {
    var root = document.documentElement;
    var stored = null;
    try { stored = localStorage.getItem('argand-theme'); } catch (error) { /* storage can be off */ }
    var light = stored === 'light' || (stored !== 'dark' && window.matchMedia && matchMedia('(prefers-color-scheme: light)').matches);
    root.setAttribute('data-theme', light ? 'light' : 'dark');
    root.classList.add('js');
})();
