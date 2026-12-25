#pragma once

// Веб-страница управления маской. Один HTML без внешних ресурсов:
// точка доступа не имеет интернета, все стили и скрипты встроены.
// Темная матричная тема, тач-таргеты от 48px, мобильный-первый, 320px без
// горизонтального скролла. Семантика: header/main/section, h1-h2, label,
// dl для статуса, output для значения скорости, role=group на режимах.

static const char PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#060907">
<title>WrenchMask</title>
<style>
/* палитра: темная база + матричный зеленый акцент, контраст текста от 4.9:1 */
:root{color-scheme:dark;
--bg:#060907;--bg2:#0A130C;--card:#0C130E;--field:#080D09;
--raise:#131C15;--raise-h:#1B2A1F;--raise-a:#0F1811;
--bd:#223028;--bd-h:#3A5244;
--fg:#E4EFE7;--muted:#93A69A;
--ac:#35F06A;--ac-h:#5BFF8F;--on-ac:#06170C;--ac-dim:rgba(53,240,106,.12);
--err:#FF7575;--ok:#7DFFB2;
--s1:4px;--s2:8px;--s3:12px;--s4:16px;--s5:24px;
--r1:10px;--r2:14px;
--shadow:0 10px 28px rgba(0,0,0,.45)}
*{box-sizing:border-box;margin:0;padding:0}
[hidden]{display:none!important}
html{-webkit-text-size-adjust:100%}
body{background:linear-gradient(180deg,var(--bg2),var(--bg) 260px) repeat-x var(--bg);color:var(--fg);font:16px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;max-width:640px;margin:0 auto;padding:10px 14px 28px;padding:10px max(14px,env(safe-area-inset-right)) calc(28px + env(safe-area-inset-bottom)) max(14px,env(safe-area-inset-left))}
header{display:flex;align-items:baseline;justify-content:space-between;gap:var(--s2);padding:16px var(--s1) var(--s3);flex-wrap:wrap}
h1{font-size:1.375rem;font-weight:700;letter-spacing:.04em}
h1::before{content:"";display:inline-block;width:.5em;height:.5em;margin-right:.5em;background:var(--ac);border-radius:3px;box-shadow:0 0 14px rgba(53,240,106,.55);vertical-align:baseline}
#vbat{color:var(--muted);font-variant-numeric:tabular-nums;font-size:.9375rem}
#vbat.low{color:var(--err);font-weight:700}
section{background:var(--card);border:1px solid var(--bd);border-radius:var(--r2);padding:var(--s4);margin-bottom:14px;box-shadow:var(--shadow)}
h2{font-size:1.0625rem;font-weight:600;letter-spacing:.01em;margin-bottom:var(--s3);display:flex;align-items:center;gap:var(--s2)}
h2::before{content:"";width:18px;height:2px;background:var(--ac);border-radius:1px;flex:none}
dl{font-size:.9375rem}
dl div{display:flex;justify-content:space-between;align-items:baseline;gap:var(--s3);padding:6px 0}
dt{color:var(--muted)}
dd{font-weight:600;text-align:right;overflow-wrap:anywhere}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(124px,1fr));gap:var(--s2)}
button,input,output{font:inherit;color:var(--fg)}
button{background:var(--raise);border:1px solid var(--bd);border-radius:var(--r1);min-height:48px;padding:8px 12px;cursor:pointer;transition:background .15s,border-color .15s,box-shadow .15s,transform .06s}
button:hover{background:var(--raise-h);border-color:var(--bd-h)}
button:active{background:var(--raise-a);transform:translateY(1px)}
button:disabled{opacity:.45;cursor:not-allowed;transform:none}
button:disabled:hover{background:var(--raise);border-color:var(--bd)}
:focus-visible{outline:2px solid var(--ac);outline-offset:2px}
.mbtn{min-height:52px;text-align:left}
.mbtn b{display:block;font-weight:600;font-size:.9375rem}
.mbtn span{display:block;font-size:.75rem;color:var(--muted);margin-top:1px}
.mbtn.sel{border-color:var(--ac);background:var(--ac-dim);box-shadow:inset 0 0 0 1px var(--ac)}
.mbtn.sel:hover{background:rgba(53,240,106,.18)}
.picrow{display:flex;align-items:center;gap:10px;margin-top:var(--s3)}
.picrow button{width:56px;font-size:1.25rem;font-weight:700;padding:0}
#picname{flex:1;text-align:center;overflow-wrap:anywhere}
label{display:block;font-size:.8125rem;color:var(--muted);margin-bottom:6px}
input[type=text],input[type=password]{width:100%;background:var(--field);border:1px solid var(--bd);border-radius:var(--r1);min-height:48px;padding:8px 12px}
input::placeholder{color:#748A7D}
input:disabled{opacity:.45}
.formrow{display:flex;gap:var(--s2)}
.formrow input{flex:1;min-width:0}
.primary{background:var(--ac);border-color:var(--ac);color:var(--on-ac);font-weight:700;white-space:nowrap;box-shadow:0 0 18px rgba(53,240,106,.2)}
.primary:hover{background:var(--ac-h);border-color:var(--ac-h)}
.primary:active{background:var(--ac);transform:translateY(1px)}
button.primary:disabled,button.primary:disabled:hover{background:var(--ac);border-color:var(--ac);color:var(--on-ac);box-shadow:none}
#hist{list-style:none;display:flex;flex-direction:column;gap:var(--s2)}
#hist button{width:100%;text-align:left;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#hist .empty{color:var(--muted);font-size:.9rem;padding:4px 0}
.speedrow{display:flex;align-items:center;gap:var(--s3)}
#speed{flex:1;min-width:0;height:48px;accent-color:var(--ac)}
#speedval{min-width:74px;text-align:right;font-weight:700;font-variant-numeric:tabular-nums}
.hint{color:var(--muted);font-size:.8125rem;margin-top:var(--s2)}
#otafile{width:100%;background:var(--field);border:1px solid var(--bd);border-radius:var(--r1);min-height:48px;padding:8px 12px;color:var(--muted)}
#otafile::file-selector-button{font:inherit;color:var(--fg);background:var(--raise);border:1px solid var(--bd);border-radius:var(--r1);min-height:38px;padding:4px 12px;margin:0 10px 0 0;cursor:pointer}
#otabar{height:10px;background:var(--field);border:1px solid var(--bd);border-radius:5px;overflow:hidden;margin-top:var(--s3)}
#otafill{height:100%;width:0;background:var(--ac);transition:width .2s}
#otabar.wait #otafill{width:30%;animation:slide 1.1s infinite alternate ease-in-out}
@keyframes slide{from{margin-left:-30%}to{margin-left:100%}}
#otaperc{font-size:.8125rem;color:var(--muted);margin-top:6px;text-align:right;font-variant-numeric:tabular-nums}
#msg{position:fixed;left:50%;transform:translateX(-50%);bottom:calc(16px + env(safe-area-inset-bottom));max-width:92%;background:var(--raise);border:1px solid var(--bd);border-radius:var(--r1);padding:12px 16px;display:none;font-size:.9rem;z-index:10;box-shadow:var(--shadow)}
#msg.ok{border-color:var(--ac);color:var(--ok)}
#msg.err{border-color:var(--err);color:var(--err)}
@media (min-width:600px){
body{padding-top:20px}
section{padding:var(--s5)}
.grid{grid-template-columns:repeat(auto-fill,minmax(148px,1fr))}
}
@media (prefers-reduced-motion:reduce){*{transition:none!important;animation:none!important}}
</style>
</head>
<body>
<header>
<h1>WrenchMask</h1>
<p id="vbat">-.- В</p>
</header>

<main>
<section aria-labelledby="h-status">
<h2 id="h-status">Статус</h2>
<dl>
<div><dt>Режим</dt><dd id="modename">-</dd></div>
<div><dt>Сеть</dt><dd id="ssid">-</dd></div>
</dl>
<p class="hint" id="gap" style="margin-top:0"></p>
</section>

<section aria-labelledby="h-modes">
<h2 id="h-modes">Режим работы</h2>
<div class="grid" id="modes" role="group" aria-label="Режимы анимации"></div>
<div class="picrow" id="picrow" hidden>
<button type="button" id="prevpic" aria-label="Предыдущая картинка">&lt;</button>
<span id="picname"></span>
<button type="button" id="nextpic" aria-label="Следующая картинка">&gt;</button>
</div>
</section>

<section aria-labelledby="h-text">
<h2 id="h-text">Своя фраза</h2>
<form id="textform">
<label for="phrase">Текст для бегущей строки</label>
<div class="formrow">
<input type="text" id="phrase" placeholder="Например: DEDSEC">
<button type="submit" class="primary" id="send">Запустить</button>
</div>
</form>
<p class="hint" id="texthint"></p>
</section>

<section aria-labelledby="h-hist">
<h2 id="h-hist">Последние фразы</h2>
<p class="hint" style="margin-top:0">Тап по фразе запускает ее на маске.</p>
<ul id="hist"></ul>
</section>

<section aria-labelledby="h-speed">
<h2 id="h-speed">Скорость анимации</h2>
<label for="speed">Множитель скорости всех анимаций</label>
<div class="speedrow">
<input type="range" id="speed">
<output id="speedval" for="speed" aria-live="off">x1.00</output>
</div>
<p class="hint" id="speedhint"></p>
</section>

<section aria-labelledby="h-pass">
<h2 id="h-pass">Смена пароля</h2>
<form id="passform" novalidate>
<label for="pass">Новый пароль Wi-Fi</label>
<div class="formrow">
<input type="password" id="pass" autocomplete="new-password" placeholder="Новый пароль">
<button type="submit" id="setpass">Сменить</button>
</div>
</form>
<p class="hint" id="passhint"></p>
</section>

<section aria-labelledby="h-ota">
<h2 id="h-ota">Обновление прошивки</h2>
<dl>
<div><dt>Текущая версия</dt><dd id="fw">-</dd></div>
</dl>
<form id="otaform">
<label for="otafile">Файл прошивки .bin из папки dist</label>
<div class="formrow">
<input type="file" id="otafile" accept=".bin">
<button type="submit" class="primary" id="otasend" disabled>Обновить</button>
</div>
</form>
<p class="hint">Во время загрузки анимация маски останавливается.</p>
<div id="otabar" role="progressbar" aria-valuemin="0" aria-valuemax="100" aria-valuenow="0" aria-label="Прогресс обновления прошивки" hidden><div id="otafill"></div></div>
<p id="otaperc" aria-hidden="true"></p>
<p class="hint" id="otahint" aria-live="polite"></p>
</section>
</main>

<div id="msg" role="status" aria-live="polite"></div>

<script>
"use strict";
// Резервные значения LIM действуют только до первого опроса /api/state,
// источник истины - ответ /api/state (значения из config.h) (A29, A69):
// до первого опроса скорость 0.5/0.25/3.0, дальше все из ответа.
var LIM={maxlen:150,passmin:8,passmax:63,picmode:10,vlow:2.7,speed:0.5,speedmin:0.25,speedmax:3.0,speedstep:0.05},POLLMS=5000;
var speedDrag=false,speedPending=false,speedSendTimer=null;
var MODES=[
[0,"Главная","кресты и круги"],[1,"Строка","бегущий текст"],
[2,"Мимими","мигание линий"],[3,"Миг","короткая вспышка"],
[4,"Тревога","восклицания"],[5,"Вопрос","знаки вопроса"],
[6,"Сердца","пульс"],[7,"Козел","GoGoat"],
[8,"Фак","FuckYou"],[9,"Скобки","уголки"],[10,"Картинка","листается"]];
var $=function(id){return document.getElementById(id)};
var msgTimer=null;
function showMsg(text,ok){var m=$("msg");m.textContent=text;m.className=ok?"ok":"err";m.style.display="block";clearTimeout(msgTimer);msgTimer=setTimeout(function(){m.style.display="none"},3000)}
function post(url,params){return fetch(url,{method:"POST",body:new URLSearchParams(params)}).then(function(r){return r.json()})}
function bytes(s){try{return new TextEncoder().encode(s).length}catch(e){return unescape(encodeURIComponent(s)).length}}
// запасное имя режима для строки статуса: серверное s.modename главное,
// локальная таблица не знает только служебный LOWBATT (MIMIMI и Mиг,
// хоть они и временные, в ней есть)
function modeTitle(id){for(var i=0;i<MODES.length;i++)if(MODES[i][0]===id)return MODES[i][1];return null}
function buildModes(){
  var g=$("modes");g.innerHTML="";
  MODES.forEach(function(m){
    var b=document.createElement("button");
    b.type="button";b.className="mbtn";b.dataset.id=m[0];b.setAttribute("aria-pressed","false");
    b.innerHTML="<b>"+m[1]+"</b><span>"+m[2]+"</span>";
    b.addEventListener("click",function(){
      post("/api/mode",{id:m[0]}).then(function(r){if(!r.ok)showMsg(r.error,false);loadState()}).catch(function(){showMsg("Нет связи с маской",false)});
    });
    g.appendChild(b);
  });
}
// Лимиты ввода из LIM: длины полей, границы слайдера и подписи. Вызывается
// на старте (дефолты) и из applyState после каждого опроса /api/state.
// Пока ползунок в руке (speedDrag) или висит незавершенная отправка (speedPending),
// опрос не дергает ни его, ни подпись (A35, A42).
function applyLimits(){
  $("phrase").maxLength=LIM.maxlen;
  $("pass").minLength=LIM.passmin;
  $("pass").maxLength=LIM.passmax;
  $("texthint").textContent="Кириллица и латиница, до "+LIM.maxlen+" байт. Фраза сохранится в списке ниже.";
  $("passhint").textContent="От "+LIM.passmin+" до "+LIM.passmax+" символов. После смены пароля переподключитесь к сети вручную.";
  var sp=$("speed");
  sp.min=LIM.speedmin;sp.max=LIM.speedmax;sp.step=LIM.speedstep;
  if(!speedDrag&&!speedPending){sp.value=LIM.speed;$("speedval").textContent="x"+Number(LIM.speed).toFixed(2)}
  $("speedhint").textContent="Множитель скорости всех анимаций, от x"+LIM.speedmin.toFixed(2)+" до x"+LIM.speedmax.toFixed(2)+". Сохраняется в памяти маски.";
}
function applyState(s){
  ["maxlen","passmin","passmax","picmode","vlow","speed","speedmin","speedmax","speedstep"].forEach(function(k){if(typeof s[k]==="number")LIM[k]=s[k]});
  applyLimits();
  var bs=document.querySelectorAll(".mbtn");
  bs.forEach(function(b){
    var on=+b.dataset.id===s.mode;
    b.classList.toggle("sel",on);
    b.setAttribute("aria-pressed",on?"true":"false");
  });
  $("modename").textContent=s.modename||modeTitle(s.mode)||"-";
  $("picrow").hidden=s.mode!==LIM.picmode;
  $("picname").textContent=s.picname||"";
  $("ssid").textContent=s.ssid;
  $("fw").textContent=s.fw||"-";
  // телеметрия: максимальный разрыв итераций loop за окно опроса
  $("gap").textContent="Разрыв цикла: "+(typeof s.maxloopgap==="number"?s.maxloopgap:0)+" мс";
  // без датчика АКБ вольтаж не показываем: 0.00 В - ложь (A31)
  var hasBatt=s.vbatok===1;
  var v=hasBatt?s.vbat.toFixed(2)+" В":"Нет датчика";
  $("vbat").textContent=v;
  $("vbat").classList.toggle("low",hasBatt&&s.vbat>0&&s.vbat<LIM.vlow);
}
function loadState(){
  fetch("/api/state").then(function(r){return r.json()}).then(applyState).catch(function(){});
}
function loadHistory(){
  fetch("/api/history").then(function(r){return r.json()}).then(function(list){
    var h=$("hist");h.innerHTML="";
    if(!list.length){var li=document.createElement("li");li.className="empty";li.textContent="Пока пусто";h.appendChild(li);return}
    list.forEach(function(t){
      var li=document.createElement("li");
      var b=document.createElement("button");
      b.type="button";b.textContent=t;b.title=t;
      b.addEventListener("click",function(){sendText(t)});
      li.appendChild(b);h.appendChild(li);
    });
  }).catch(function(){});
}
function sendText(t){
  if(bytes(t)>LIM.maxlen){showMsg("Фраза длиннее "+LIM.maxlen+" байт",false);return}
  post("/api/text",{text:t}).then(function(r){
    if(r.ok){showMsg("Запущено",true);loadHistory()}else showMsg(r.error,false);
  }).catch(function(){showMsg("Нет связи с маской",false)});
}
$("textform").addEventListener("submit",function(e){
  e.preventDefault();
  var v=$("phrase").value.trim();
  if(!v){showMsg("Введите фразу",false);return}
  sendText(v);
});
$("prevpic").addEventListener("click",function(){post("/api/mode",{id:LIM.picmode,pic:"prev"}).then(loadState)});
$("nextpic").addEventListener("click",function(){post("/api/mode",{id:LIM.picmode,pic:"next"}).then(loadState)});
// подпись летит на каждый input, отправка - только на change (отпускание)
$("speed").addEventListener("input",function(){
  $("speedval").textContent="x"+parseFloat(this.value).toFixed(2);
});
// пока ползунок в руке, 5-секундный опрос не перетаскивает его обратно (A35).
// сброс по pointerup/pointercancel, а не по change: клик без движения не оставляет
// флаг поднятым навсегда (A45), между change и POST слайдер держит speedPending (A42)
$("speed").addEventListener("pointerdown",function(){speedDrag=true});
$("speed").addEventListener("touchstart",function(){speedDrag=true},{passive:true});
$("speed").addEventListener("pointerup",function(){speedDrag=false});
$("speed").addEventListener("pointercancel",function(){speedDrag=false});
$("speed").addEventListener("change",function(){
  var sl=this;
  var val=sl.value; // захват немедленно: опрос не может откатить значение до POST (A42)
  speedPending=true;
  // дебаунс 500 мс: серии change от стрелок клавиатуры не штампуют POST (A36)
  if(speedSendTimer)clearTimeout(speedSendTimer);
  speedSendTimer=setTimeout(function(){
    speedSendTimer=null;
    post("/api/speed",{speed:val}).then(function(r){
      speedPending=false;
      if(r.ok){
        LIM.speed=r.speed;sl.value=r.speed;
        $("speedval").textContent="x"+Number(r.speed).toFixed(2);
        showMsg("Скорость x"+Number(r.speed).toFixed(2),true);
      }else{showMsg(r.error,false);loadState()}
    }).catch(function(){speedPending=false;showMsg("Нет связи с маской",false);loadState()});
  },500);
});
$("passform").addEventListener("submit",function(e){
  e.preventDefault();
  var p=$("pass").value;
  if(p.length<LIM.passmin||p.length>LIM.passmax){showMsg("Пароль от "+LIM.passmin+" до "+LIM.passmax+" символов",false);return}
  post("/api/password",{pass:p}).then(function(r){
    if(r.ok){showMsg("Пароль изменен, переподключитесь",true);$("pass").value=""}
    else showMsg(r.error,false);
  }).catch(function(){showMsg("Нет связи с маской",false)});
});
// OTA-обновление. XHR вместо fetch: только upload.onprogress показывает
// процент отправки файла. Никаких внешних ресурсов - все встроено в страницу.
// После ответа маска перезагрузится и соединение оборвется: poll /api/state
// с повторными попытками ловит подъем и показывает новую версию.
// Прогресс-бар: #otabar хранит role=progressbar и aria-valuenow, проценты
// пишутся в #otaperc без aria-live - скринридер не трещит на каждом чанке.
var otaBusy=false;
function otaProgress(p){
  var bar=$("otabar");
  bar.classList.remove("wait");
  bar.setAttribute("aria-valuenow",p);
  $("otafill").style.width=p+"%";
  $("otaperc").textContent="Загрузка "+p+"%";
}
function otaReset(){
  otaBusy=false;
  $("otafile").disabled=false;
  $("otafile").value="";
  $("otasend").disabled=true; // файла после сброса нет
  $("otabar").hidden=true;
  $("otabar").classList.remove("wait");
  $("otabar").setAttribute("aria-valuenow",0);
  $("otafill").style.width="0";
  $("otaperc").textContent="";
}
function otaPoll(n){
  fetch("/api/state").then(function(r){return r.json()}).then(function(s){
    applyState(s);
    $("otabar").hidden=true;
    // версия берется из опроса поднявшейся маски, а не из ответа /update (A94)
    $("otahint").textContent="Обновление завершено. Версия "+(s.fw||"?");
    showMsg("Обновление завершено",true);
    otaReset();
  }).catch(function(){
    if(n>0){setTimeout(function(){otaPoll(n-1)},1500);return}
    $("otabar").hidden=true;
    $("otahint").textContent="Маска не отвечает. Обновите страницу.";
    otaReset();
  });
}
$("otafile").addEventListener("change",function(){
  $("otasend").disabled=!this.files.length; // без файла кнопка неактивна
  $("otahint").textContent="";
});
$("otaform").addEventListener("submit",function(e){
  e.preventDefault();
  if(otaBusy)return;
  var f=$("otafile").files[0];
  if(!f){showMsg("Выберите файл прошивки",false);return}
  otaBusy=true;
  $("otafile").disabled=true;
  $("otasend").disabled=true; // блокировка на время загрузки
  $("otabar").hidden=false;
  otaProgress(0);
  $("otahint").textContent="";
  var x=new XMLHttpRequest();
  x.open("POST","/update");
  x.timeout=120000; // лимит всей загрузки целиком, мс: большая прошивка по медленному WiFi льется дольше минуты (A94)
  x.upload.onprogress=function(ev){
    if(!ev.lengthComputable)return;
    otaProgress(Math.min(100,Math.round(ev.loaded/ev.total*100)));
  };
  x.onload=function(){
    var r=null;
    try{r=JSON.parse(x.responseText)}catch(e){}
    if(r&&r.ok){
      $("otabar").classList.add("wait"); // полоса ожидания ребута
      $("otabar").removeAttribute("aria-valuenow"); // indeterminate: значения нет
      $("otaperc").textContent="";
      $("otahint").textContent="Прошивка загружена, маска перезагружается...";
      setTimeout(function(){otaPoll(60)},1500);
    }else{
      $("otabar").hidden=true;
      $("otahint").textContent=(r&&r.error)||("Ошибка обмена, код "+x.status);
      otaReset();
    }
  };
  x.onerror=function(){
    $("otabar").hidden=true;
    $("otahint").textContent="Нет связи с маской";
    otaReset();
  };
  x.ontimeout=function(){ // то же снятие блокировки, но по таймауту загрузки (Q55)
    $("otabar").hidden=true;
    $("otahint").textContent="Время загрузки истекло";
    otaReset();
  };
  var fd=new FormData();
  fd.append("file",f,f.name);
  x.send(fd);
});
buildModes();
applyLimits();
loadState();
loadHistory();
setInterval(loadState,POLLMS);
</script>
</body>
</html>
)rawliteral";
