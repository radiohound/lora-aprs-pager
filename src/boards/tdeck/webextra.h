// Added to the phone setup page (src/webui.h) on the T-Deck: its name, and the settings for parts or savings it does not have are not shown.
// The hidden fields are still sent back with their values; the application puts its own limits on them (tdeckLimits in app.cpp).
#pragma once
static const char TDECK_PAGE_EXTRA[] = R"HTML(<script>
document.title='T-Deck setup';
document.getElementById('startrow').style.display='';
for(const h of document.querySelectorAll('h1,h2'))h.textContent=h.textContent.replace('T-LoRa Pager','T-Deck').replace(/^Pager$/,'T-Deck').replace('Battery, screen off','GPS and map');
for(const i of ['haptic','gpssl','gpsmv','gpsst','rxd','hgyro','gpsmo','gpsoff','slow40']){
 const e=document.getElementById(i);if(!e)continue;
 const d=e.closest('details');if(d){d.style.display='none';continue}
 const b=e.closest('.chk')||e;const n=b.nextElementSibling;if(n&&n.tagName=='SMALL')n.style.display='none';b.style.display='none';
 const l=document.querySelector('label[for="'+i+'"]');if(l)l.style.display='none'}
</script>)HTML";
