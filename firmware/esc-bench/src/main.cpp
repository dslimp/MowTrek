#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "bench.h"
#include "page.h"
#include "screen.h"

namespace {
using namespace bench;
constexpr uint8_t Esc=18, Button=0, Channel=0;
#if CONFIG_IDF_TARGET_ESP32S3
constexpr uint8_t Sense=16, Data=8, Clock=9;
#else
constexpr uint8_t Sense=19, Data=21, Clock=22;
#endif
constexpr bool UseSH1106=false;
WebServer server(80);
Session session;
Screen screen;
portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE edges=portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t lastRise=0, lastPeriod=0, lastSample=0;
volatile uint16_t widths[5]={};
volatile uint8_t count=0, slot=0;
uint16_t center=0;
bool tested=false, displayPresent=false, pwmReady=false, stopped=false;
char password[15]={};

void IRAM_ATTR capture() {
    const uint32_t now=micros();
    const bool high=digitalRead(Sense);
    portENTER_CRITICAL_ISR(&edges);
    if(high) {
        lastPeriod=now-lastRise;
        lastRise=now;
    } else {
        const uint32_t width=now-lastRise;
        if(lastPeriod>=18000 && lastPeriod<=22000 && width>=800 && width<=2200) {
            widths[slot]=width;
            slot=(slot+1)%5;
            if(count<5) ++count;
            lastSample=now;
        } else count=0;
    }
    portEXIT_CRITICAL_ISR(&edges);
}

uint16_t readTester() {
    uint16_t samples[5];
    portENTER_CRITICAL(&edges);
    if(micros()-lastSample>150000) count=0;
    bool valid=count==5;
    for(int i=0;i<5;i++) samples[i]=widths[i];
    portEXIT_CRITICAL(&edges);
    if(!valid) return 0;
    for(int i=1;i<5;i++) for(int j=i;j>0 && samples[j]<samples[j-1];j--) {
        uint16_t t=samples[j];
        samples[j]=samples[j-1];
        samples[j-1]=t;
    }
    return samples[2];
}

struct Status {
    View v;
    uint16_t zero;
    bool ready,probe,oled;
};

Status status() {
    portENTER_CRITICAL(&lock);
    Status s{session.v,center,pwmReady,tested,displayPresent};
    portEXIT_CRITICAL(&lock);
    return s;
}

void control(void*) {
    uint16_t last=0;
    uint32_t previous=millis();
    for(;;) {
        bool pressed=digitalRead(Button)==LOW;
        uint32_t now=millis();
        portENTER_CRITICAL(&lock);
        if(stopped || now-previous>100) {
            session.stop(now);
            stopped=false;
        } else session.tick(now,pressed);
        if(session.v.phase==Phase::Done && session.v.run==Run::Probe) tested=true;
        const uint16_t us=session.enabled?session.v.us:0;
        portEXIT_CRITICAL(&lock);
        previous=now;
        if(us && us!=last) {
            ledcWrite(Channel,duty(us));
            if(!last) {
                ledcAttachPin(Esc,Channel);
                portENTER_CRITICAL(&lock);
                pwmReady=true;
                portEXIT_CRITICAL(&lock);
            }
            last=us;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void monitor(void*) {
    screen.begin(Data,Clock,UseSH1106);
    uint32_t prev=0;
    Phase phase=Phase::Idle;
    bool flash=false;
    for(;;) {
        auto s=status();
        uint32_t now=millis();
        if(s.v.phase!=phase || flash!=s.v.flash || now-prev>=140) {
            phase=s.v.phase;
            flash=s.v.flash;
            prev=now;
            screen.show(s.v,s.ready,readTester());
            portENTER_CRITICAL(&lock);
            displayPresent=screen.present();
            portEXIT_CRITICAL(&lock);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

const char* jsonBool(bool flag) { return flag?"true":"false"; }

void getState() {
    auto s=status();
    char result[400];
    snprintf(result,sizeof(result),
        R"({"on":%s,"input":%u,"zero":%u,"us":%u,"phase":"%s","mode":"%s","step":%u,"count":%u,"sec":%u,"busy":%s,"tested":%s,"mark":%s,"oled":%s,"levels":[%u,%u,%u,%u]})",
        jsonBool(s.ready),readTester(),s.zero,s.v.us,name(s.v.phase),label(s.v.run),
        s.v.step,s.v.steps(),s.v.seconds,jsonBool(s.v.busy()),jsonBool(s.probe),
        jsonBool(s.v.flash),jsonBool(s.oled),s.zero+Steps[0],s.zero+Steps[1],s.zero+Steps[2],s.zero+Steps[3]);
    server.sendHeader("Cache-Control","no-store");
    server.send(200,"application/json",result);
}

void enableOutput() {
    String value=server.arg("v");
    if(value.length()!=4 || value!=String(value.toInt()) || readTester()!=0) {
        server.send(400,"text/plain; charset=utf-8","Отсоедини тестер и введи целое число в мкс.");
        return;
    }
    uint16_t us=value.toInt();
    portENTER_CRITICAL(&lock);
    bool ok=session.enable(us);
    if(ok) center=us;
    portEXIT_CRITICAL(&lock);
    server.send(ok?200:409,"text/plain; charset=utf-8",ok?"OK":"Допустимо 1450–1550 мкс, один раз после включения.");
}

void requestRun() {
    String value=server.arg("v");
    if(value!="TEST" && value!="A" && value!="B") {
        server.send(400,"text/plain","Invalid run");
        return;
    }
    Run r=value=="A"?Run::A:value=="B"?Run::B:Run::Probe;
    portENTER_CRITICAL(&lock);
    bool ok=pwmReady && !stopped && (r==Run::Probe || tested) && session.arm(r,millis());
    portEXIT_CRITICAL(&lock);
    server.send(ok?200:409,"text/plain; charset=utf-8",ok?"OK":"Проверь нейтраль и выполни пробу.");
}

void download() {
    Log log[3];
    portENTER_CRITICAL(&lock);
    memcpy(log,session.logs,sizeof(log));
    portEXIT_CRITICAL(&lock);
    String csv="run_id,clip,elapsed_ms,phase,step,pwm_us,sync\r\n";
    csv.reserve(2200);
    for(int i=0;i<3;i++) for(int j=0;j<log[i].size;j++) {
        const Event& e=log[i].events[j];
        char row[88];
        snprintf(row,sizeof(row),"%lu,%s,%lu,%s,%u,%u,%u\r\n",
            (unsigned long)log[i].id,label(static_cast<Run>(i)),(unsigned long)e.ms,
            name(e.phase),e.step,e.us,e.phase==Phase::Measure?1:0);
        csv+=row;
    }
    server.sendHeader("Cache-Control","no-store");
    server.sendHeader("Content-Disposition","attachment; filename=bench-3508.csv");
    server.send(200,"text/csv",csv);
}

void showAccess() {
    Serial.printf("Wi-Fi: Mower-Bench    Key: %s    http://%s/\n",password,WiFi.softAPIP().toString().c_str());
}
}

void setup() {
    pinMode(Esc,OUTPUT);
    digitalWrite(Esc,LOW);
    pinMode(Button,INPUT_PULLUP);
    pinMode(Sense,INPUT_PULLDOWN);
    Serial.begin(115200);
    if(ledcSetup(Channel,50,14)!=50) {
        Serial.println("PWM failure");
        return;
    }
    attachInterrupt(digitalPinToInterrupt(Sense),capture,CHANGE);
    WiFi.persistent(false);
    WiFi.mode(WIFI_AP);
    constexpr char chars[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for(size_t i=0;i<sizeof(password)-1;i++) password[i]=chars[esp_random()%(sizeof(chars)-1)];
    if(!WiFi.softAP("Mower-Bench",password)) return;
    if(xTaskCreatePinnedToCore(control,"bench",4096,nullptr,4,nullptr,1)!=pdPASS) return;
    xTaskCreatePinnedToCore(monitor,"display",4096,nullptr,1,nullptr,1);
    server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",page);});
    server.on("/state",HTTP_GET,getState);
    server.on("/enable",HTTP_POST,enableOutput);
    server.on("/arm",HTTP_POST,requestRun);
    server.on("/stop",HTTP_POST,[]{
        portENTER_CRITICAL(&lock);
        stopped=true;
        portEXIT_CRITICAL(&lock);
        server.send(200,"text/plain","OK");
    });
    server.on("/log.csv",HTTP_GET,download);
    server.begin();
    showAccess();
}

void loop() {
    server.handleClient();
    static uint32_t last=0;
    if(millis()-last>8000 && password[0] && WiFi.softAPgetStationNum()==0) {
        last=millis();
        showAccess();
    }
    delay(2);
}
