#pragma once
const char page[] PROGMEM=R"PAGE(<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>3508 · Стенд редуктора</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;padding:22px 16px 40px;max-width:560px;background:#101719;color:#ecf5f4;font:16px/1.45 system-ui,sans-serif}
header,section,.row{display:flex;align-items:center;justify-content:space-between;gap:8px}header{font-weight:650;font-size:14px}small,p{color:#aac0c1}p{font-size:14px;margin:10px 0}
section,article{margin:18px 0;padding:16px;background:#1a282b;border:1px solid #334447;border-radius:16px}
section>div:last-child{text-align:right}strong{font-variant-numeric:tabular-nums;font-size:clamp(34px,10vw,55px);display:block;letter-spacing:-.04em}
h2{font-size:18px;margin:0 0 10px}#state{color:#7eeed8;font-size:23px;margin-top:18px;line-height:1.2}
input,button,a{font:inherit;border:0;border-radius:10px;padding:12px;min-height:48px}
button,a{font-weight:650;cursor:pointer;text-align:center;background:#80e7ce;color:#0b2421;flex:1}
input{width:93px;background:#101719;color:white;outline:1px solid #577}a{display:block;color:#9be7dc;background:#213336;text-decoration:none}
button:disabled{opacity:.42;cursor:default}#stop{width:100%;background:#ff725f;color:#240600;font-size:21px}
#conn{color:#9bc9c5}.lit{background:#d6fff5;color:#132525}.lit small{color:#202c2b}#warning{color:#ffb198}#tip{min-height:3em}
</style>
<header><span>3508 &nbsp; / &nbsp; 30∶1</span><span id="conn">Связь…</span></header>
<h1 id="state">Ожидание платы</h1>
<section id="panel"><div><small id="source">Тестер · мкс</small><strong id="pulse">—</strong></div><div><small id="timer">Время · с</small><strong id="sec">00</strong></div></section>
<button id="stop" onclick="send('stop')">СТОП</button>
<p id="warning" role="alert"></p>
<article id="setup"><h2>Проверка нейтрали</h2>
<p id="tester">Вход тестера свободен</p><p>Отключи питание ESC и отсоедини тестер. Укажи проверенную нейтраль. После подачи сигнала изменить её можно только перезапуском ESP32.</p>
<div class="row"><input id="zero" aria-label="Нейтраль, мкс" type="number" placeholder="мкс" min="1450" max="1550" inputmode="numeric"><button id="enable" disabled onclick="send('enable',el('zero').value)">Подать нейтраль</button></div></article>
<article id="runs" hidden><h2 id="profile">Программа</h2>
<p id="feedback" hidden></p><p id="tip"></p><div class="row"><button id="probe" onclick="send('arm','TEST')">Проба</button><button id="dry" onclick="send('arm','A')">A · До</button><button id="wet" onclick="send('arm','B')">B · После</button></div>
<p id="levels"></p><p>Проба длится 3 с на первой ступени. В каждом дубле четыре замера по 20 с. При рывках или отсутствии вращения сразу нажми BOOT и отключи питание ESC.</p>
<a href="/log.csv">Скачать журнал CSV</a></article>
<article><h2>Проверка по метке</h2><p>Введи время десяти полных оборотов выходного диска по видео.</p>
<div class="row"><input type="number" min="0" step="0.01" placeholder="сек" aria-label="Секунд на 10 оборотов" oninput="rpm(this.valueAsNumber)"><span id="rpm">— об/мин</span></div></article>
<script>
const el=id=>document.getElementById(id);
function rpm(s){el('rpm').textContent=s>0?'Диск '+(600/s).toFixed(1)+' · мотор ≈ '+Math.round(18000/s)+' об/мин':'— об/мин'}
const phases={IDLE:'Нейтраль',ARM:'Подтверди на плате',START:'Обратный отсчёт',RAMP:'Разгон',WAIT:'Стабилизация',REC:'Замер',DOWN:'Снижение',DONE:'Готово',STOP:'Остановлено'};
function render(s){
 if(el('conn').textContent==='Нет связи')el('warning').textContent='';
 el('conn').textContent=s.oled?'Плата · OLED':'Плата на связи';
 el('setup').hidden=s.on;el('runs').hidden=!s.on;
 el('source').textContent=s.on?'Команда · мкс':'Тестер · мкс';
 el('state').textContent=!s.on?'Выход отключён':(s.busy?s.mode+' · ':'')+phases[s.phase]+(s.busy&&s.step?' '+s.step+'/'+s.count:'');
 el('pulse').textContent=s.on?s.us:s.input||'—';
 el('sec').textContent=String(s.sec).padStart(2,'0');
 el('timer').textContent=['ARM','START'].includes(s.phase)?'Осталось · с':'Время · с';
 el('panel').classList.toggle('lit',s.mark);
 el('tester').textContent=s.input?'На входе '+s.input+' мкс. Запиши значение при неподвижном моторе.':'Стабильного входного PWM нет';
 el('enable').disabled=s.on||s.input>0;
 el('feedback').hidden=!s.input;
 el('feedback').textContent='Измерено на входе '+s.input+' мкс';
 el('profile').textContent='Нейтраль '+s.zero+' мкс';
 el('levels').textContent=s.levels.join('  →  ')+' мкс';
 el('tip').textContent=s.phase==='ARM'?'Удерживай BOOT одну секунду и отпусти. Для отмены нажми СТОП.':s.busy?'Для остановки нажми BOOT на плате. Закрытие страницы не остановит цикл.':s.tested?'Выбери дубль. Запуск подтверждается кнопкой BOOT.':'Проверь, что в нейтрали мотор стоит. Сначала выбери пробу.';
 el('probe').disabled=s.busy;el('dry').disabled=el('wet').disabled=s.busy||!s.tested;
}
async function send(route,v=''){
 try{const r=await fetch('/'+route,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'v='+encodeURIComponent(v)});el('warning').textContent=r.ok?'':await r.text()}catch{offline()}
}
function offline(){
 el('conn').textContent='Нет связи';el('state').textContent='Статус неизвестен';el('pulse').textContent=el('sec').textContent='—';
 el('warning').textContent='Для остановки нажми BOOT на плате или отключи питание ESC.';
 for(let id of ['enable','probe','dry','wet'])el(id).disabled=true;
}
async function poll(){
 const c=new AbortController(),t=setTimeout(()=>c.abort(),1500);
 try{const r=await fetch('/state',{signal:c.signal,cache:'no-store'});render(await r.json())}catch{offline()}finally{clearTimeout(t);setTimeout(poll,160)}
}poll();
</script></html>)PAGE";
