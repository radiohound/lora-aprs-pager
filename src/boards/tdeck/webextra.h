// Added to the phone setup page (src/webui.h) on the T-Deck: its name, and the settings for parts or savings it does not have are not shown.
// The hidden fields are still sent back with their values; the application puts its own limits on them (tdeckLimits in app.cpp).
#pragma once
static const char TDECK_PAGE_EXTRA[] = R"HTML(<script>
document.title='T-Deck setup';
document.getElementById('startrow').style.display='';
for(const h of document.querySelectorAll('h1,h2'))h.textContent=h.textContent.replace('T-LoRa Pager','T-Deck').replace(/^Pager$/,'T-Deck').replace('Battery, screen off','GPS and map');
NAME='T-Deck';
document.getElementById('turnnote').textContent='With the screen off the GPS stays on while you are moving.';
document.getElementById('gpsmvl').textContent='While moving the GPS stays on and checks every';
const tw=document.createTreeWalker(document.querySelector('form'),NodeFilter.SHOW_TEXT);
for(let n;(n=tw.nextNode());)n.nodeValue=n.nodeValue.replace(/\b([Tt]he) pager\b/g,'$1 T-Deck').replace('Any key or knob turn','Any key or trackball move').replace('without a key or knob','without a key or trackball');
for(const i of ['haptic','rxd','hgyro','gpsmo','gpsoff','slow40']){
 const e=document.getElementById(i);if(!e)continue;
 const d=e.closest('details');if(d){d.style.display='none';continue}
 const b=e.closest('.chk')||e;const n=b.nextElementSibling;if(n&&n.tagName=='SMALL')n.style.display='none';b.style.display='none';
 const l=document.querySelector('label[for="'+i+'"]');if(l)l.style.display='none'}
</script>)HTML";
