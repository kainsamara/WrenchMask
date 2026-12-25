#pragma once

// Веб-страница управления маской. Один HTML без внешних ресурсов:
// точка доступа не имеет интернета, все стили и скрипты встроены.
// Палитра темной темы, тач-таргеты крупнее 44px, адаптив под телефон.

static const char PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>WrenchMask</title>
<style>
:root{color-scheme:dark;--bg:#0F172A;--card:#1B2336;--fg:#F8FAFC;--muted:#94A3B8;--bd:#334155;--ac:#22C55E;--acd:#166534;--err:#EF4444}
*{box-sizing:border-box;margin:0;padding:0}
[hidden]{display:none!important}
body{background:var(--bg);color:var(--fg);font:16px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;padding:0 14px 32px;max-width:640px;margin:0 auto}
header{display:flex;align-items:baseline;justify-content:space-between;gap:8px;padding:18px 2px 10px;flex-wrap:wrap}
h1{font-size:1.35rem;letter-spacing:.03em}
h1 small{color:var(--muted);font-weight:400;font-size:.8rem}
#vbat{color:var(--muted);font-variant-numeric:tabular-nums}
#vbat.low{color:var(--err);font-weight:700}
section{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:16px;margin-bottom:14px}
h2{font-size:1rem;margin-bottom:12px;color:var(--fg)}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:8px}
button,input{font:inherit;color:var(--fg)}
button{background:#223049;border:1px solid var(--bd);border-radius:10px;min-height:48px;padding:8px 12px;cursor:pointer;transition:background .15s,border-color .15s}
button b{display:block;font-weight:600}
button span{display:block;font-size:.75rem;color:var(--muted);margin-top:2px}
button:hover{background:#2A3B58}
button:active{background:#1E2C44}
:focus-visible{outline:2px solid var(--ac);outline-offset:2px}
.mbtn.sel{border-color:var(--ac);background:rgba(34,197,94,.14)}
.picrow{display:flex;align-items:center;gap:10px;margin-top:12px}
.picrow button{width:56px;font-size:1.3rem;padding:0}
#picname{flex:1;text-align:center;color:var(--fg)}
.row{display:flex;gap:8px;margin-top:10px}
#phrase{flex:1;background:#0D1424;border:1px solid var(--bd);border-radius:10px;min-height:48px;padding:8px 12px}
#phrase::placeholder{color:var(--muted)}
.primary{background:var(--ac);border-color:var(--ac);color:#0F172A;font-weight:700;white-space:nowrap}
.primary:hover{background:#16A34A}
#hist{list-style:none;display:flex;flex-direction:column;gap:8px}
#hist button{width:100%;text-align:left;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#hist .empty{color:var(--muted);font-size:.9rem;padding:4px 0}
.setrow{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:6px 0;color:var(--muted)}
.setrow b{color:var(--fg);font-weight:600}
.speedrow{display:flex;align-items:center;gap:12px;margin-top:4px}
#speed{flex:1;min-height:48px;accent-color:var(--ac);background:transparent}
#speedval{min-width:70px;text-align:right;font-weight:600;font-variant-numeric:tabular-nums}
.hint{color:var(--muted);font-size:.8rem;margin-top:8px}
#otafile{flex:1;background:#0D1424;border:1px solid var(--bd);border-radius:10px;min-height:48px;padding:8px 12px;color:var(--muted)}
#otafile::file-selector-button{font:inherit;color:var(--fg);background:#223049;border:1px solid var(--bd);border-radius:10px;min-height:38px;padding:4px 12px;margin:0 10px 0 0;cursor:pointer}
#otafile:disabled,#otasend:disabled{opacity:.5;cursor:not-allowed}
#otaprogress{width:100%;height:14px;margin-top:10px;accent-color:var(--ac)}
#msg{position:fixed;left:50%;transform:translateX(-50%);bottom:16px;max-width:92%;background:#223049;border:1px solid var(--bd);border-radius:10px;padding:10px 16px;display:none;font-size:.9rem;z-index:5}
#msg.ok{border-color:var(--ac);color:var(--ac)}
#msg.err{border-color:var(--err);color:#F87171}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body>
<header>
<h1>WrenchMask</h1>
<div id="vbat">-.- В</div>
</header>

<section>
<h2>Режим работы</h2>
<div class="grid" id="modes"></div>
<div class="picrow" id="picrow" hidden>
<button id="prevpic" aria-label="Предыдущая картинка">&lt;</button>
<span id="picname"></span>
<button id="nextpic" aria-label="Следующая картинка">&gt;</button>
</div>
</section>

<section>
<h2>Своя фраза</h2>
<form id="textform" class="row">
<input id="phrase" placeholder="Текст для бегущей строки" aria-label="Текст для бегущей строки">
<button class="primary" id="send" type="submit">Запустить</button>
</form>
<div class="hint" id="texthint"></div>
</section>

<section>
<h2>Последние фразы</h2>
<ul id="hist"></ul>
</section>

<section>
<h2>Скорость анимации</h2>
<div class="speedrow">
<input type="range" id="speed" aria-label="Скорость анимации">
<span id="speedval"></span>
</div>
<div class="hint" id="speedhint"></div>
</section>

<section>
<h2>Настройки</h2>
<div class="setrow"><span>Сеть</span><b id="ssid"></b></div>
<div class="setrow"><span>Напряжение АКБ</span><b id="vbat2"></b></div>
<form id="passform" class="row">
<input id="pass" type="password" autocomplete="new-password" placeholder="Новый пароль Wi-Fi" aria-label="Новый пароль Wi-Fi">
<button id="setpass" type="submit">Сменить</button>
</form>
<div class="hint" id="passhint"></div>
</section>

<section>
<h2>Обновление прошивки</h2>
<div class="setrow"><span>Текущая версия</span><b id="fw">-</b></div>
<form id="otaform" class="row">
<input type="file" id="otafile" accept=".bin" aria-label="Файл прошивки .bin">
<button class="primary" id="otasend" type="submit" disabled>Обновить</button>
</form>
<div class="hint">Файл .bin из папки dist. Во время загрузки анимация маски останавливается.</div>
<progress id="otaprogress" max="100" value="0" hidden aria-label="Прогресс обновления прошивки"></progress>
<div class="hint" id="otahint"></div>
</section>

<div id="msg" role="status"></div>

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
function buildModes(){
  var g=$("modes");g.innerHTML="";
  MODES.forEach(function(m){
    var b=document.createElement("button");
    b.className="mbtn";b.dataset.id=m[0];b.setAttribute("aria-pressed","false");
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
  $("picrow").hidden=s.mode!==LIM.picmode;
  $("picname").textContent=s.picname||"";
  $("ssid").textContent=s.ssid;
  $("fw").textContent=s.fw||"-";
  // без датчика АКБ вольтаж не показываем: 0.00 В - ложь (A31)
  var hasBatt=s.vbatok===1;
  var v=hasBatt?s.vbat.toFixed(2)+" В":"Нет датчика";
  $("vbat").textContent=v;
  $("vbat").classList.toggle("low",hasBatt&&s.vbat>0&&s.vbat<LIM.vlow);
  $("vbat2").textContent=v;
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
      b.textContent=t;b.title=t;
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
var otaBusy=false;
function otaReset(){
  otaBusy=false;
  $("otafile").disabled=false;
  $("otafile").value="";
  $("otasend").disabled=true; // файла после сброса нет
}
function otaPoll(n){
  fetch("/api/state").then(function(r){return r.json()}).then(function(s){
    applyState(s);
    $("otaprogress").hidden=true;
    // версия берется из опроса поднявшейся маски, а не из ответа /update (A94)
    $("otahint").textContent="Обновление завершено. Версия "+(s.fw||"?");
    showMsg("Обновление завершено",true);
    otaReset();
  }).catch(function(){
    if(n>0){setTimeout(function(){otaPoll(n-1)},1500);return}
    $("otaprogress").hidden=true;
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
  $("otaprogress").hidden=false;
  $("otaprogress").value=0;
  $("otahint").textContent="Загрузка 0%";
  var x=new XMLHttpRequest();
  x.open("POST","/update");
  x.timeout=120000; // лимит всей загрузки целиком, мс: большая прошивка по медленному WiFi льется дольше минуты (A94)
  x.upload.onprogress=function(ev){
    if(!ev.lengthComputable)return;
    var p=Math.min(100,Math.round(ev.loaded/ev.total*100));
    $("otaprogress").value=p;
    $("otahint").textContent="Загрузка "+p+"%";
  };
  x.onload=function(){
    var r=null;
    try{r=JSON.parse(x.responseText)}catch(e){}
    if(r&&r.ok){
      $("otaprogress").removeAttribute("value"); // индикатор ожидания ребута
      $("otahint").textContent="Прошивка загружена, маска перезагружается...";
      setTimeout(function(){otaPoll(60)},1500);
    }else{
      $("otaprogress").hidden=true;
      $("otahint").textContent=(r&&r.error)||("Ошибка обмена, код "+x.status);
      otaReset();
    }
  };
  x.onerror=function(){
    $("otaprogress").hidden=true;
    $("otahint").textContent="Нет связи с маской";
    otaReset();
  };
  x.ontimeout=function(){ // то же снятие блокировки, но по таймауту загрузки (Q55)
    $("otaprogress").hidden=true;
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
