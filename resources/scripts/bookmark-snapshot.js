/* One bounded pass in Chromium's isolated world after an ordinary bookmark visit.
   No requests, cookies, storage, field contents, full text or mutation observers. */
(()=>{
    const NONE='', MAX_NODES=280, MAX_FIELDS=48;
    if(document.contentType!=='text/html'||!document.head||!document.body)return NONE;
    const norm=s=>String(s||'').slice(0,240).replace(/[\u0000-\u001f\u007f\u200b-\u200f\u202a-\u202e]/g,' ').replace(/\s+/g,' ').trim();
    const clean=s=>norm(s).replace(/^\(\d{1,8}\)\s*/,'').replace(/\b\d{1,2}:\d{2}(?::\d{2})?\s*(?:am|pm)?\b/ig,'').trim().slice(0,160);
    const sensitive=/(?:password|passkey|one-time-code|credit-card|cc-number|current-password|new-password|bearer|two-factor)/i;
    const noisy=/(?:^|[\s_-])(?:ad|ads|banner|promo|recommend(?:ed|ations)?|ticker|countdown|counter|clock|stats|sponsor(?:ed)?|sidebar|related|comments?|trending|reviews?|share|live|notifications?|visitor|cookie|modal|market-ticker)(?:$|[\s_-])/i;
    const personal=/(?:^|[\s_-])(?:logged-in|signed-in|authenticated|account-menu|user-menu|profile-menu|session-user)(?:$|[\s_-])/i;
    const denyMeta=/(?:noindex|noarchive|no-store|private|nofollow,?\s*noindex)/i;
    if(personal.test(norm(document.body.className))||document.body.isContentEditable)return NONE;
    const metadata={};let n=0,canonical=false;for(let e=document.head.firstElementChild;e;e=e.nextElementSibling){
        if(++n>180)return NONE;
        if(e.tagName==='LINK'&&e.rel==='canonical'&&e.href===location.href)canonical=true;
        if(e.tagName==='META'){
            const k=norm(e.getAttribute('name')||e.getAttribute('property')||e.getAttribute('http-equiv')).toLowerCase();
            const val=norm(e.getAttribute('content'));
            if((k==='robots'||k==='googlebot'||k==='cache-control')&&denyMeta.test(val))return NONE;
            if((k==='user-login'||k==='current-user'||k==='csrf-token'||k==='authenticated-user')&&val)return NONE;
            if(['og:title','og:type','og:description','description','product:price:amount','product:price:currency'].includes(k))metadata[k]=val;
            if(k==='og:url'&&val===location.href)canonical=true;
        }
    }
    // Scan a bounded prefix for privacy signals before sampling content. Fail
    // closed for body text if the document is too complex to screen.
    let inspected=0,inputs=0,forms=0,main=null,article=null,truncated=false;
    const skipContent=new Set(['SCRIPT','STYLE','SVG','IFRAME','TEMPLATE','NOSCRIPT']);
    for(let e=document.body.firstElementChild;e;){
        if(++inspected>850){truncated=true;break;}
        const t=e.tagName;
        if(t==='MAIN'||e.getAttribute('role')==='main')main=main||e;
        if(t==='ARTICLE')article=article||e;
        if(t==='INPUT'){
            if(++inputs>MAX_FIELDS||sensitive.test(norm(e.type)+' '+norm(e.getAttribute('autocomplete'))+' '+norm(e.getAttribute('name'))))return NONE;
        }
        if(t==='FORM'&&(++forms>12||(e.getAttribute('method')||'get').toLowerCase()!=='get'))return NONE;
        if(t==='A'&&/\/(?:logout|log-out|signout|sign-out)(?:[/?#]|$)/i.test(norm(e.getAttribute('href'))))return NONE;
        if(personal.test(norm(e.id)+' '+norm(e.getAttribute('class')))||e.getAttribute('contenteditable')==='true')return NONE;
        if(!skipContent.has(t)&&e.firstElementChild){e=e.firstElementChild;continue;}
        while(e&&e!==document.body&&!e.nextElementSibling)e=e.parentElement;
        if(!e||e===document.body)break;e=e.nextElementSibling;
    }
    const title=clean(metadata['og:title']||document.title);
    if(!title||/^(?:sign in|log in|my account|checkout|inbox|личный кабинет|вход в аккаунт)\b/i.test(title))return NONE;
    const description=clean(metadata['og:description']||metadata.description||'');
    // On large documents do not inspect further. Compare only published SEO
    // metadata if the origin explicitly permits shared caching, and the canonical
    // URL matches this bookmark. Never fall back to sampling a private dashboard.
    if(truncated){
        if(!__DT_SHARED_PUBLIC__||!canonical||!metadata['og:title']||description.length<35)return NONE;
        return 'SEO:'+title+'\n'+description;
    }
    let root=article||main||document.body;
    const parts=['T:'+title], tags=['H1','H2','H3'], seen=new Set(), blocked=new Set(['SCRIPT','STYLE','NAV','ASIDE','FOOTER','HEADER','FORM','BUTTON','IFRAME','TIME','SVG','DIALOG','NOSCRIPT']);
    const hasNoise=e=>e.hidden||e.getAttribute('aria-hidden')==='true'||e.hasAttribute('aria-live')||blocked.has(e.tagName)||noisy.test(norm(e.getAttribute('class'))+' '+norm(e.id))||/display\s*:\s*none|visibility\s*:\s*hidden/i.test(e.getAttribute('style')||'');
    // Do not call innerText or aggregate textContent: both can walk arbitrary subtrees.
    function directText(e){let words='',visited=0;
        function read(el,depth){if(depth>2||visited>=20||words.length>=180)return;for(let c=el.firstChild;c&&visited<20&&words.length<180;c=c.nextSibling){visited++;
            if(c.nodeType===3)words+=' '+c.data.slice(0,160);else if(c.nodeType===1&&!hasNoise(c))read(c,depth+1);
        }}read(e,0);return clean(words);}
    if(description.length>=35)parts.push('D:'+description);
    let nodes=0,hs=0,paragraphs=0;
    for(let p=root.firstElementChild;p&&nodes<MAX_NODES;){
        ++nodes;const skip=hasNoise(p);
        if(!skip&&tags.includes(p.tagName)&&hs<5){
            const t=directText(p);if(t&&!seen.has(t)&&!/^\d+[\s\d.,%:+/–-]*$/.test(t)&&!/(?:views?|readers?|просмотров|visitors?|followers?)\s*[:\d]|\d+\s*(?:views?|readers?|просмотров|visitors?|followers?)/i.test(t)){
                const box=p.getBoundingClientRect();if(box.width&&box.height){parts.push(p.tagName+':'+t);seen.add(t);hs++;}
            }
        }
        if(!skip&&p.tagName==='P'&&paragraphs<2){
            const t=directText(p);if(t.length>=35&&!/\d+\s*(?:views?|readers?|просмотров|visitors?|followers?)|(?:seconds?|minutes?) ago/i.test(t)){
                const box=p.getBoundingClientRect();if(box.width&&box.height){parts.push('P:'+t);paragraphs++;}
            }
        }
        if(!skip&&p.firstElementChild){p=p.firstElementChild;continue;}
        while(p&&p!==root&&!p.nextElementSibling)p=p.parentElement;
        if(!p||p===root)break;p=p.nextElementSibling;
    }
    const amount=metadata['product:price:amount']||'',currency=metadata['product:price:currency']||'';
    if(/^\d{1,10}(?:[.,]\d{1,4})?$/.test(amount)&&/^[A-Z]{3}$/.test(currency))parts.push('PRICE:'+Number(amount.replace(',','.'))+':'+currency);
    // A flapping tab title alone is not reliable. Require a real heading, public article detail or explicit product facts.
    return parts.length>1 ? parts.join('\n').slice(0,1200):NONE;
})()
