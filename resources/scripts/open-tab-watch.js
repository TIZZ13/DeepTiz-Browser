/* Local open-tab sample, ApplicationWorld only.
   coarse is the existing bounded bookmark privacy sample, never returned as a whole.
   The observer sends a document-specific random notification, not any page content. */
(function(coarse, token, sharedPublic, provider, expected) {
    const key='__deepTizOpenTabObserver';
    try{window[key]?.stop();}catch{}
    if(!coarse||typeof coarse!=='string'||location.href!==expected||window!==window.top)return {};
    const norm=s=>String(s||'').slice(0,240)
        .replace(/[\u0000-\u001f\u007f\u200b-\u200f\u202a-\u202e\u2060-\u206f]/g,' ')
        .replace(/^\s*\(\d{1,8}\)\s*/,'').replace(/\b\d{1,2}:\d{2}(?::\d{2})?\s*(?:am|pm)?\b/ig,' ')
        .replace(/\b\d[\d.,\s]*\s*(?:views?|readers?|visitors?|followers?|likes?|просмотров|читателей|посетителей)\b/ig,' ')
        .replace(/\s+/g,' ').trim().slice(0,160);
    const useful=s=>{
        if(s.length<4||!/[\p{L}]/u.test(s))return false;
        if(/^(?:loading(?:\.{3}|…)?|please wait|new tab|sign in|log in|my account|checkout|inbox|access denied|error 40[134]|вход в аккаунт|личный кабинет|загрузка|доступ запрещён)(?:\s|[.!?…]|$)/i.test(s))return false;
        if(/(?:\b(?:unread|notification|message)s?\s*[:\d]|\b\d+\s*(?:unread|notification|message)s?|\b(?:new notification|new message)s?\b)/i.test(s))return false;
        return !/(?:[\w.+-]+@[\w.-]+\.[a-z]{2,}|(?:\d[\s()-]*){10,})/i.test(s);
    };
    const meta={}; let canonical=false, headNodes=[], count=0;
    for(let e=document.head?.firstElementChild;e;e=e.nextElementSibling){
        if(++count>180)return {};
        if(e.tagName==='LINK'&&e.rel==='canonical'&&e.href===location.href)canonical=true;
        if(e.tagName==='TITLE')headNodes.push(e);
        if(e.tagName==='META'){
            const n=norm(e.getAttribute('name')||e.getAttribute('property')).toLowerCase();
            const val=norm(e.getAttribute('content'));
            if(['og:url','og:title','product:price:amount','product:price:currency','octolytics-dimension-repository_public','octolytics-dimension-repository_nwo'].includes(n))meta[n]=val;
            if(['og:title','og:url','product:price:amount','product:price:currency','robots','googlebot'].includes(n))headNodes.push(e);
        }
    }
    canonical=canonical||meta['og:url']===location.href;
    // The provider paths get the same response and body privacy gate as any other
    // URL; in addition GitHub must explicitly mark the exact repository public;
    // Steam's exact canonical store app is required. No API call is made here.
    if(provider.startsWith('gh:')){
        if(meta['octolytics-dimension-repository_public']!=='true'||String(meta['octolytics-dimension-repository_nwo']||'').toLowerCase()!==provider.slice(3))return {};
    }else if(provider.startsWith('steam:')){
        if(!canonical&&!sharedPublic)return {};
    }
    const data={};const lines=coarse.slice(0,1200).split('\n');
    const seo=lines[0]?.startsWith('SEO:');
    const publishedTitle=norm((lines[0]||'').replace(/^(?:T|SEO):/,''));
    if(seo){
        // The reused sampler only emits SEO for an explicitly shared, canonical
        // response with useful public OG fields; do not broaden that fallback.
        if(!sharedPublic||!canonical||!useful(publishedTitle))return {};
        data.title=publishedTitle;
    }else{
        const h1=norm(lines.find(s=>s.startsWith('H1:'))?.slice(3)||'');
        const h2=norm(lines.find(s=>s.startsWith('H2:'))?.slice(3)||'');
        if(useful(h1))data.heading=h1;
        else if(useful(h2)&&(!provider||canonical||sharedPublic))data.heading=h2;
        const domTitle=norm(document.title);
        const title=useful(domTitle)?domTitle:publishedTitle;
        const pm=lines.find(s=>s.startsWith('PRICE:'))?.match(/^PRICE:(\d{1,10}(?:\.\d{1,4})?):([A-Z]{3})$/);
        if(pm&&(canonical||sharedPublic)&&useful(title)){data.amount=pm[1];data.currency=pm[2];}
        // Ordinary compact public pages may omit both canonical and shared-cache
        // metadata. Require the actual meaningful heading together with a title
        // in that case. Private/auth/form responses were excluded by the sampler.
        if(!data.heading&&!(data.amount&&data.currency))return {};
        if(!useful(title))return {};
        data.title=title;
    }
    if(!data.title)return {};
    let later=0,stopped=false,observer;
    const stop=()=>{stopped=true;if(later)clearTimeout(later);observer?.disconnect();};
    observer=new MutationObserver(()=>{
        if(stopped||later)return;
        later=setTimeout(()=>{
            later=0;if(stopped)return;
            if(location.href!==expected){stop();return;}
            console.info(token);
        },1800);
    });
    try{
        // No whole-body/subtree observation, no poll, no animation/timers unless
        // a real mutation occurs. Head additions and a few small text/meta nodes.
        observer.observe(document.head,{childList:true});
        for(const e of headNodes.slice(0,8)){
            if(e.tagName==='TITLE')observer.observe(e,{childList:true,characterData:true,subtree:true});
            else observer.observe(e,{attributes:true,attributeFilter:['content']});
        }
        if(!seo&&data.heading){
            let found=0,scanned=0;
            const noise=/(?:^|[\s_-])(?:ad|ads|banner|promo|ticker|countdown|counter|clock|stats|sponsor|sidebar|related|comments?|trending|reviews?|share|live|notifications?|visitor|cookie|modal)(?:$|[\s_-])/i;
            const skipTags=new Set(['SCRIPT','STYLE','SVG','IFRAME','TEMPLATE','NOSCRIPT','NAV','ASIDE','FOOTER','FORM','DIALOG']);
            for(let e=document.body?.firstElementChild;e&&scanned++<280&&found<3;){
                const skip=skipTags.has(e.tagName)||e.hidden||e.getAttribute('aria-hidden')==='true'||e.hasAttribute('aria-live')||noise.test(norm(e.id)+' '+norm(e.getAttribute('class')));
                if(!skip&&['H1','H2'].includes(e.tagName)){
                    // Watch short headline components (not arbitrary large nested subtrees).
                    let kids=0;for(let n=e.firstChild;n&&kids<20;n=n.nextSibling)kids++;
                    if(kids<20){
                        observer.observe(e,{childList:true,subtree:false});
                        let num=0;
                        for(let c=e.firstChild;c&&num++<12;c=c.nextSibling){
                            if(c.nodeType===3)observer.observe(c,{characterData:true});
                            else if(c.nodeType===1&&c.firstChild?.nodeType===3&&c.firstChild===c.lastChild){
                                observer.observe(c,{childList:true});observer.observe(c.firstChild,{characterData:true});
                            }
                        }
                        if(e.parentNode&&e.parentNode!==document.body)observer.observe(e.parentNode,{childList:true});
                        found++;
                    }
                }
                if(!skip&&e.firstElementChild){e=e.firstElementChild;continue;}
                while(e&&e!==document.body&&!e.nextElementSibling)e=e.parentElement;
                if(!e||e===document.body)break;e=e.nextElementSibling;
            }
        }
        window[key]={stop};
    }catch{stop();}
    return data;
})(__DT_OPEN_COARSE__,__DT_OPEN_TOKEN__,__DT_OPEN_SHARED__,__DT_OPEN_PROVIDER__,__DT_OPEN_EXPECTED__)
