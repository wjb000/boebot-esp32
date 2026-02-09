#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>

const char* ssid = "usr";
const char* password = "pswd";

#define LEFT_PIN 2
#define RIGHT_PIN 1

#define LEFT_STOP 1399
#define LEFT_FWD_START 1402
#define LEFT_FWD_MAX 1800
#define LEFT_BACK_START 1390
#define LEFT_BACK_MAX 1200

#define RIGHT_STOP 1537
#define RIGHT_FWD_START 1529
#define RIGHT_FWD_MAX 1200
#define RIGHT_BACK_START 1541
#define RIGHT_BACK_MAX 1800

float current_left = 0;
float current_right = 0;
unsigned long lastCommand = 0;

WebServer server(80);
WebSocketsServer webSocket(81);

String page = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name="apple-mobile-web-app-capable" content="yes">
<title>BoeBot Control</title>
<style>
*{margin:0;padding:0;box-sizing:border-box;-webkit-tap-highlight-color:transparent;user-select:none}
body{background:#000;color:#0f0;font-family:monospace;overflow:hidden;height:100vh;display:flex;flex-direction:column}
#top{padding:15px;text-align:center;background:#111}
h1{font-size:24px;margin:0}
#main{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:center;padding:20px;gap:20px}
#speedbar{display:flex;align-items:center;gap:10px;padding:15px;background:#111;border-radius:10px;width:100%;max-width:500px}
#speedbar span{min-width:50px;font-size:20px;font-weight:bold}
input[type=range]{flex:1;height:35px;-webkit-appearance:none;background:#222;border-radius:15px;outline:none}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:35px;height:35px;background:#0f0;border-radius:50%;cursor:pointer;box-shadow:0 0 15px #0f0}
input[type=range]::-moz-range-thumb{width:35px;height:35px;background:#0f0;border-radius:50%;cursor:pointer;box-shadow:0 0 15px #0f0;border:none}
#status{background:#0f0;color:#000;padding:20px 40px;border-radius:20px;font-weight:bold;font-size:32px;box-shadow:0 0 30px #0f0}
#instructions{color:#0a0;font-size:18px;text-align:center}
.key{display:inline-block;background:#111;border:2px solid #0a0;padding:5px 10px;border-radius:5px;margin:0 3px}
</style>
</head>
<body>
<div id="top"><h1>BOEBOT CONTROL</h1></div>
<div id="main">
<div id="speedbar">
<span id="spd">80%</span>
<input type="range" id="speed" min="0" max="100" value="80">
</div>
<div id="status">STOPPED</div>
<div id="instructions">
Use <span class="key">W</span><span class="key">A</span><span class="key">S</span><span class="key">D</span> keys to control the robot
</div>
</div>
<script>
let speed=80;
let moveInterval=null;
const keys={w:0,s:0,a:0,d:0};
let ws;

function connectWS(){
ws=new WebSocket('ws://'+location.hostname+':81');
ws.onopen=()=>{
console.log('WebSocket connected');
send(0,0);
};
ws.onclose=()=>{
console.log('WebSocket disconnected, reconnecting...');
setTimeout(connectWS,1000);
};
}
connectWS();

document.getElementById('speed').oninput=function(){
speed=this.value;
document.getElementById('spd').innerText=speed+'%';
};

function send(fwd,turn){
if(!ws||ws.readyState!==WebSocket.OPEN)return;
const s=speed/100;
let l=Math.max(-1,Math.min(1,(fwd+turn)*s));
let r=Math.max(-1,Math.min(1,(fwd-turn)*s));
ws.send(l.toFixed(3)+','+r.toFixed(3));
}

function updateKeys(){
const fwd=keys.w-keys.s;
const turn=keys.d-keys.a;
if(fwd||turn){
send(fwd,turn);
showStatus('MOVING');
}else{
send(0,0);
showStatus('STOPPED');
}
}

function startKeyLoop(){
if(moveInterval)return;
moveInterval=setInterval(()=>{
const fwd=keys.w-keys.s;
const turn=keys.d-keys.a;
send(fwd,turn);
},5);
}

function stopKeyLoop(){
if(moveInterval){
clearInterval(moveInterval);
moveInterval=null;
}
}

document.addEventListener('keydown',e=>{
const k=e.key.toLowerCase();
if(k in keys&&!keys[k]){
keys[k]=1;
send(keys.w-keys.s,keys.d-keys.a);
startKeyLoop();
}
});

document.addEventListener('keyup',e=>{
const k=e.key.toLowerCase();
if(k in keys){
keys[k]=0;
const anyKey=keys.w||keys.s||keys.a||keys.d;
if(!anyKey){
stopKeyLoop();
send(0,0);
send(0,0);
send(0,0);
setTimeout(()=>send(0,0),1);
setTimeout(()=>send(0,0),2);
}else{
send(keys.w-keys.s,keys.d-keys.a);
}
}
});

function showStatus(msg){
document.getElementById('status').innerText=msg;
}
</script>
</body>
</html>
)rawliteral";

void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
    if(type == WStype_TEXT) {
        String msg = String((char*)payload);
        int commaIdx = msg.indexOf(',');
        if(commaIdx > 0) {
            current_left = constrain(msg.substring(0, commaIdx).toFloat(), -1.0, 1.0);
            current_right = constrain(msg.substring(commaIdx + 1).toFloat(), -1.0, 1.0);
            lastCommand = millis();
        }
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(LEFT_PIN, OUTPUT);
    pinMode(RIGHT_PIN, OUTPUT);
    ledcAttach(LEFT_PIN, 50, 14);
    ledcAttach(RIGHT_PIN, 50, 14);

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) delay(500);
    Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());

    server.on("/", []() { server.send(200, "text/html", page); });
    server.begin();

    webSocket.begin();
    webSocket.onEvent(webSocketEvent);

    Serial.println("READY!");
}

void writeMicros(uint8_t pin, float us) {
    ledcWrite(pin, (uint32_t)((us / 20000.0) * 16383.0));
}

float mapLeftServo(float speed) {
    if (speed > 0.01) return LEFT_FWD_START + (speed * (LEFT_FWD_MAX - LEFT_FWD_START));
    if (speed < -0.01) return LEFT_BACK_START + (speed * (LEFT_BACK_START - LEFT_BACK_MAX));
    return LEFT_STOP;
}

float mapRightServo(float speed) {
    if (speed > 0.01) return RIGHT_FWD_START - (speed * (RIGHT_FWD_START - RIGHT_FWD_MAX));
    if (speed < -0.01) return RIGHT_BACK_START + (-speed * (RIGHT_BACK_MAX - RIGHT_BACK_START));
    return RIGHT_STOP;
}

void loop() {
    server.handleClient();
    webSocket.loop();

    // Auto-stop if no command for 50ms (safety timeout)
    if (millis() - lastCommand > 50) {
        current_left = 0;
        current_right = 0;
    }

    writeMicros(LEFT_PIN, mapLeftServo(current_left));
    writeMicros(RIGHT_PIN, mapRightServo(current_right));
}
