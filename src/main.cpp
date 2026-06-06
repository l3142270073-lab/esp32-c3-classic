#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <WiFi.h>
#include <LittleFS.h>

// ── 引脚 ─────────────────────────────────────────────
#define SCL  8
#define SDA  9
#define CLK  2
#define DT   3
#define SW   10
#define BACK 4

U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

// ── 菜单 / 硬编码图书 ────────────────────────────────
const char* menu[]  = {"继续阅读","图书列表","设置","开启WiFi上传"};
const int   MENU_N  = 4;
const char* books[] = {"三体.txt","活着.txt","围城.txt","红楼梦.txt","百年孤独.txt","平凡的世界.txt","局外人.txt"};
const int   BOOK_N  = 7;
const char* chaps[] = {"第一章 疯狂年代","第二章 寂静的春天","第三章 红岸基地","第四章 三体问题","第五章 面壁者","第六章 宇宙闪烁","第七章 黑暗森林"};
const int   CHAP_N  = 7;

const char* txt[] = {
    "天还没亮汪淼就已经","醒了他看了一眼窗外","的烟囱知道今天又将",
    "是个难熬的日子他起","身穿好衣服走出了房","间楼道里传来邻居家",
    "的收音机声汪淼没有","理会径直下了楼外面","的街道上雾气很重能",
    "见度不到五十米他裹","紧了大衣快步走向研","究所的方向路上几乎",
    "没有什么行人这让他","很是不安他总觉得有","人在暗处注视着他但",
    "每次回看只是雾中若","隐若现的建筑轮廓那","雾仿佛有生命一般在",
    "城市的街道上缓缓流","动着这条街他走过无","数次却从没见过如此",
    "浓厚的雾霾那些高大","的烟囱在雾中变成模","糊的巨人吐着白色的",
    "气息汪淼加快脚步走","进研究所大门门卫老","张裹着军大衣向他点",
    "头致意  今天真冷","啊老张说  是啊汪","淼应了一声      "
};
const int LINE_N = 30;

// ── 状态 ─────────────────────────────────────────────
enum { ST_MENU, ST_LIST, ST_READ, ST_CHAP, ST_SETTING, ST_WIFI };
int  state=ST_MENU, prevState=ST_MENU, cursor=0, scroll=0, listTop=0;
bool redraw=true, powerOn=true, wifiOn=false;
#define VISIBLE 2

// ── 动态图书 ─────────────────────────────────────────
struct DynBook {
    String name;
    bool   isDynamic; // true = LittleFS file, false = hardcoded
};
DynBook dynBooks[20];
int     dynBookN = 0;
bool    readingDynamic = false; // current book is from LittleFS

// 动态文本缓存 (用于上传文件)
char*  dynBuf  = nullptr;
int    dynBufSize = 0;
int    dynLineN = 0;
int    dynLineIdx[200]; // line start offsets in dynBuf
int    dynLineLen[200]; // length of each line in bytes

// ── WiFi ─────────────────────────────────────────────
WiFiServer wifiServer(80);
const char* WIFI_SSID = "ESP32-eReader";
const char* WIFI_PASS = "";  // 开放网络

// ── 按键 ─────────────────────────────────────────────
struct Btn { int pin; bool prev,trig,longTrig; unsigned long t0; bool held; };
Btn swBtn={SW,HIGH}, bkBtn={BACK,HIGH};

void pollBtn(Btn& b){
    bool v=digitalRead(b.pin); unsigned long t=millis();
    if(v!=b.prev){b.prev=v;
        if(v==LOW){b.t0=t;b.held=true;}
        else{if(b.held&&!b.longTrig&&(t-b.t0)<1000)b.trig=true;b.held=b.longTrig=false;}
    }
    if(b.held&&!b.longTrig&&(t-b.t0)>1500)b.longTrig=true;
}

volatile int encVal=0;
void IRAM_ATTR encISR(){
    if(digitalRead(CLK)==digitalRead(DT)) encVal--; else encVal++;
}

// ── LittleFS 工具 ────────────────────────────────────
void scanBooks(){
    dynBookN = 0;
    for(int i=0;i<BOOK_N && dynBookN<20;i++){
        dynBooks[dynBookN].name = books[i];
        dynBooks[dynBookN].isDynamic = false;
        dynBookN++;
    }
    if(!LittleFS.begin(false)) return;
    File root = LittleFS.open("/");
    if(!root) return;
    File f = root.openNextFile();
    while(f && dynBookN<20){
        String nm = String(f.name());
        if(nm.startsWith("/")) nm = nm.substring(1);
        if(nm.endsWith(".txt")){
            // 避免与硬编码书名重复
            bool dup = false;
            for(int i=0;i<dynBookN;i++) if(dynBooks[i].name==nm){dup=true;break;}
            if(!dup){
                dynBooks[dynBookN].name = nm;
                dynBooks[dynBookN].isDynamic = true;
                dynBookN++;
            }
        }
        f = root.openNextFile();
    }
    f.close();
    root.close();
}

void freeDynText(){
    if(dynBuf){free(dynBuf);dynBuf=nullptr;}
    dynBufSize=0; dynLineN=0;
}

bool loadDynText(const String& filename){
    freeDynText();
    if(!LittleFS.begin(false)) return false;
    File f = LittleFS.open("/"+filename,"r");
    if(!f) return false;

    int total = f.size();
    if(total<1){f.close();return false;}
    dynBuf = (char*)malloc(total+256); // extra for null terminators
    if(!dynBuf){f.close();return false;}
    dynBufSize = total;
    f.readBytes(dynBuf,total);
    f.close();

    // 拆分为显示行 (每行 ≤8个中文字符, 尊重换行)
    int src=0, lineIdx=0;
    while(src<total && lineIdx<200){
        dynLineIdx[lineIdx] = src;
        int charCnt=0, lineStart=src;
        while(charCnt<8 && src<total){
            unsigned char c = dynBuf[src];
            if(c=='\r'){src++;if(src<total&&dynBuf[src]=='\n')src++;break;}
            if(c=='\n'){src++;break;}
            int clen=1;
            if((c&0x80)==0) clen=1;
            else if((c&0xE0)==0xC0) clen=2;
            else if((c&0xF0)==0xE0) clen=3;
            else clen=1;
            if(src+clen>total) break;
            src+=clen; charCnt++;
        }
        dynLineLen[lineIdx] = src - lineStart;
        lineIdx++;
    }
    dynLineN = lineIdx;
    return true;
}

void restoreDynText(){
    freeDynText();
}

// ── WiFi / Web 服务器 ────────────────────────────────
void startWiFi(){
    scanBooks();
    WiFi.softAP(WIFI_SSID, WIFI_PASS);
    wifiServer.begin();
    wifiOn = true;
}

void stopWiFi(){
    wifiServer.stop();
    WiFi.softAPdisconnect(true);
    wifiOn = false;
}

// ── 返回 HTML 页面 ────────────────────────────────────
String buildPage(){
    // 计算剩余空间（遍历文件累加大小）
    size_t totalPart = 0x270000; // LittleFS 分区 2.44MB
    size_t usedBytes = 0;
    if(LittleFS.begin(false)){
        File root = LittleFS.open("/");
        if(root){
            File f = root.openNextFile();
            while(f){ usedBytes += f.size(); f = root.openNextFile(); }
            root.close();
        }
    }
    size_t freeKb = (totalPart > usedBytes) ? ((totalPart - usedBytes) / 1024) : 0;

    String html = R"(<!DOCTYPE html>
<html lang="zh-CN"><head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 电子书上传</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{font-family:-apple-system,system-ui,sans-serif;background:#12121a;color:#cdd6f4;max-width:500px;margin:0 auto;padding:16px}
h1{font-size:1.2em;text-align:center;color:#89b4fa;margin-bottom:10px}
.card{background:#1e1e2e;border-radius:12px;padding:16px;margin-bottom:12px}
.info{display:flex;justify-content:space-between;font-size:.85em;color:#6c7086;margin-bottom:8px}
.info span{color:#a6e3a1}
input[type=file]{display:none}
.file-label{display:block;background:#313244;color:#cdd6f4;text-align:center;padding:12px;border-radius:8px;cursor:pointer;font-size:.95em}
.file-label:active{background:#45475a}
.upload-btn{width:100%;margin-top:10px;padding:12px;background:#89b4fa;color:#12121a;border:none;border-radius:8px;font-size:1em;font-weight:bold;cursor:pointer}
.upload-btn:active{opacity:.8}
.fname{display:block;margin-top:10px;font-size:.85em;color:#a6e3a1;text-align:center}
ul{list-style:none}
li{display:flex;justify-content:space-between;align-items:center;padding:10px 0;border-bottom:1px solid #313244;font-size:.9em}
li:last-child{border-bottom:none}
.del{background:#f38ba8;color:#12121a;border:none;border-radius:6px;padding:4px 12px;font-size:.8em;cursor:pointer}
.empty{text-align:center;color:#6c7086;padding:20px;font-size:.9em}
</style></head><body>
<h1>📚 ESP32 电子书上传</h1>
<div class="card">
<div class="info">剩余空间 <span id=free>)" + String(freeKb) + R"( KB</span></div>
<form action=/upload method=post enctype=multipart/form-data>
<input type=file id=f name=file accept=.txt>
<label for=f class=file-label>📤 选择 .txt 文件</label>
<button type=submit class=upload-btn>上传到 ESP32</button>
<span class=fname id=fn></span>
</form></div>
<div class=card><h2 style=font-size:1em;margin-bottom:8px;color:#a6e3a1>📁 已上传文件</h2><ul>)";

    scanBooks();
    int cnt=0;
    for(int i=0;i<dynBookN;i++){
        if(!dynBooks[i].isDynamic) continue;
        cnt++;
        html += "<li>"+dynBooks[i].name;
        File f = LittleFS.open("/"+dynBooks[i].name,"r");
        if(f){html+=" <span style=color:#6c7086;font-size:.8em>"+String(f.size()/1024)+"KB</span>";f.close();}
        // HTML-转义文件名中的引号
        String escName = dynBooks[i].name;
        escName.replace("'","&#39;");
        // 用 POST 表单提交删除 (避免 GET 缓存问题)
        html += " <form method=post action=/delete style=display:inline><input type=hidden name=file value='"+escName+"'><button type=submit class=del>删除</button></form></li>";
    }
    if(cnt==0) html += "<li class=empty>暂无上传文件</li>";

    html += R"(</ul></div>
<script>
document.getElementById('f').onchange=function(){document.getElementById('fn').textContent=this.files[0]?this.files[0].name:''}
</script></body></html>)";
    return html;
}

// ── HTTP 请求处理 ────────────────────────────────────
void handleClient(){
    WiFiClient client = wifiServer.available();
    if(!client || !client.connected()) return;

    // 1. 读取请求行 + 头部 (直到 \r\n\r\n)
    String req;
    unsigned long t0 = millis();
    while((millis()-t0) < 5000){
        while(client.available()){
            char c = client.read();
            req += c;
            if(req.endsWith("\r\n\r\n")) goto headersDone;
            if(req.length() > 4096) goto badReq;
        }
        delay(1);
    }
    badReq:
    if(req.length()<4){client.stop();return;}
    headersDone:

    // 2. 解析请求行
    int p1=req.indexOf(' '), p2=req.indexOf(' ',p1+1);
    if(p1<0||p2<0){client.stop();return;}
    String method = req.substring(0,p1);
    String path   = req.substring(p1+1,p2);

    Serial.printf("[HTTP] %s %s\n", method.c_str(), path.c_str());

    // 3. 解析 Content-Length
    int contentLen = 0;
    int clIdx = req.indexOf("Content-Length:");
    if(clIdx<0) clIdx = req.indexOf("Content-Length: ");
    if(clIdx>=0){
        int colonEnd = req.indexOf(":",clIdx);
        int clEnd = req.indexOf("\r\n",clIdx);
        if(clEnd>colonEnd){
            String clStr = req.substring(colonEnd+1, clEnd);
            clStr.trim();
            contentLen = clStr.toInt();
        }
    }

    // ═══ GET / ═════════════════════════════════════════
    if(method=="GET" && (path=="/" || path=="/index.html")){
        String page = buildPage();
        client.printf("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nCache-Control: no-cache, no-store\r\nConnection: close\r\n\r\n", page.length());
        client.print(page);
    }
    // ═══ POST /delete (表单提交，避免GET缓存) ════════════
    else if(method=="POST" && path=="/delete"){
        // 读取 POST body: file=xxx (application/x-www-form-urlencoded)
        String body;
        int hdrEnd = req.indexOf("\r\n\r\n");
        if(hdrEnd>=0) body = req.substring(hdrEnd+4);
        unsigned long t2 = millis();
        while((int)body.length() < contentLen && (millis()-t2) < 3000){
            while(client.available()){ body += (char)client.read(); }
            delay(5);
        }

        String decoded;
        int eq = body.indexOf("file=");
        if(eq>=0){
            String fname = body.substring(eq+5);
            // URL 解码 %XX
            for(int i=0;i<(int)fname.length();i++){
                if(fname[i]=='%' && i+2<(int)fname.length()){
                    char hex[3]={fname[i+1],fname[i+2],0};
                    decoded += (char)strtol(hex,NULL,16);
                    i+=2;
                } else if(fname[i]=='+'){
                    decoded += ' ';
                } else {
                    decoded += fname[i];
                }
            }
        }

        bool ok = false;
        if(decoded.length()>0){
            ok = LittleFS.remove("/"+decoded);
            Serial.printf("[DEL] '%s' -> %s\n", decoded.c_str(), ok ? "OK" : "FAIL");
        } else {
            Serial.printf("[DEL] no filename in body: %s\n", body.c_str());
        }

        // 重定向回首页
        client.print("HTTP/1.1 302 Found\r\nLocation: /\r\nCache-Control: no-cache, no-store, must-revalidate\r\nConnection: close\r\n\r\n");
    }
    // ═══ GET /delete (保留兼容) ══════════════════════════
    else if(method=="GET" && path.startsWith("/delete?file=")){
        String fname = path.substring(12);
        String decoded;
        for(int i=0;i<(int)fname.length();i++){
            if(fname[i]=='%' && i+2<(int)fname.length()){
                char hex[3]={fname[i+1],fname[i+2],0};
                decoded += (char)strtol(hex,NULL,16);
                i+=2;
            } else if(fname[i]=='+'){
                decoded += ' ';
            } else {
                decoded += fname[i];
            }
        }
        bool ok = LittleFS.remove("/"+decoded);
        Serial.printf("[DEL-GET] '%s' -> %s\n", decoded.c_str(), ok ? "OK" : "FAIL");
        client.print("HTTP/1.1 302 Found\r\nLocation: /\r\nCache-Control: no-cache, no-store, must-revalidate\r\nConnection: close\r\n\r\n");
    }
    // ═══ POST /upload ═══════════════════════════════════
    else if(method=="POST" && path=="/upload"){
        String resultMsg;
        bool   success = false;

        // 提取 Content-Type 和 boundary
        String contentType;
        int ctIdx = req.indexOf("Content-Type: ");
        if(ctIdx>=0){
            int ctEnd = req.indexOf("\r\n",ctIdx);
            if(ctEnd>ctIdx) contentType = req.substring(ctIdx+14,ctEnd);
        }
        Serial.printf("[UPL] Content-Type: %s\n", contentType.c_str());

        String boundary;
        int bIdx = contentType.indexOf("boundary=");
        if(bIdx>=0) boundary = "--" + contentType.substring(bIdx+9);
        Serial.printf("[UPL] boundary: %s\n", boundary.c_str());

        // 读取 body
        String body;
        int hdrEnd = req.indexOf("\r\n\r\n");
        if(hdrEnd>=0) body = req.substring(hdrEnd+4);

        unsigned long t1 = millis();
        while((int)body.length() < contentLen && (millis()-t1) < 15000){
            while(client.available()){
                body += (char)client.read();
                if((int)body.length() >= contentLen) goto bodyDone;
            }
            delay(5);
        }
        bodyDone:
        if((int)body.length() > contentLen) body = body.substring(0,contentLen);

        Serial.printf("[UPL] Content-Length=%d body_received=%d\n", contentLen, body.length());
        Serial.printf("[UPL] body first 80 chars: %s\n", body.substring(0, min(80,(int)body.length())).c_str());

        if(boundary.length()>4 && body.length()>0){
            String filename;
            int fnIdx = body.indexOf("filename=\"");
            if(fnIdx>=0){
                int fnEnd = body.indexOf("\"",fnIdx+10);
                if(fnEnd>fnIdx) filename = body.substring(fnIdx+10,fnEnd);
            }
            Serial.printf("[UPL] filename: '%s'\n", filename.c_str());

            if(filename.length()>0){
                int contentStart = body.indexOf("\r\n\r\n");
                if(contentStart>=0) contentStart += 4;

                String endMarker = "\r\n" + boundary + "--";
                int contentEnd = body.indexOf(endMarker);
                if(contentEnd<0){
                    endMarker = boundary + "--";
                    contentEnd = body.indexOf(endMarker);
                }
                Serial.printf("[UPL] contentStart=%d contentEnd=%d\n", contentStart, contentEnd);

                if(contentStart>0 && contentEnd>contentStart){
                    if(LittleFS.exists("/"+filename)) LittleFS.remove("/"+filename);
                    File upFile = LittleFS.open("/"+filename,"w");
                    if(upFile){
                        const char* data = body.c_str() + contentStart;
                        int dataLen = contentEnd - contentStart;
                        if(dataLen>=2 && data[dataLen-2]=='\r' && data[dataLen-1]=='\n')
                            dataLen -= 2;
                        if(dataLen>0){
                            size_t written = upFile.write((const uint8_t*)data, dataLen);
                            Serial.printf("[UPL] wrote %d/%d bytes\n", (int)written, dataLen);
                        }
                        upFile.close();
                        success = true;
                        resultMsg = "上传成功: " + filename + " (" + String(dataLen) + " 字节)";
                    } else {
                        resultMsg = "无法创建文件: " + filename;
                    }
                } else {
                    resultMsg = "解析文件内容失败 contentStart=" + String(contentStart) + " contentEnd=" + String(contentEnd);
                }
            } else {
                resultMsg = "未找到文件名 (filename=)";
            }
        } else {
            resultMsg = "boundary为空或无body boundary_len=" + String(boundary.length()) + " body_len=" + String(body.length());
        }

        if(!success && resultMsg.length()==0) resultMsg = "未知错误";

        // 返回结果页（而非302重定向，方便排查）
        String resPage = "<!DOCTYPE html><html lang=zh-CN><head><meta charset=UTF-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>上传结果</title><style>"
        "body{font-family:sans-serif;background:#12121a;color:#cdd6f4;max-width:500px;margin:0 auto;padding:20px;text-align:center}"
        ".ok{color:#a6e3a1}.fail{color:#f38ba8}"
        "a{color:#89b4fa;display:inline-block;margin-top:20px}"
        "</style></head><body>"
        "<h2 class='" + String(success?"ok":"fail") + "'>" + (success?"✅ ":"❌ ") + resultMsg + "</h2>"
        "<a href='/'>← 返回首页</a>"
        "</body></html>";
        client.printf("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", resPage.length());
        client.print(resPage);
        Serial.printf("[UPL] result: %s success=%d\n", resultMsg.c_str(), (int)success);
    }
    // ═══ 其他 ═══════════════════════════════════════════
    else {
        client.print("HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\nNot Found");
    }

    // 确保数据发送
    client.flush();
    delay(20);
    client.stop();
}

// ── 界面绘制 ─────────────────────────────────────────
void ensureVisible(){
    int n=0;
    if(state==ST_MENU)n=MENU_N;else if(state==ST_LIST)n=dynBookN;else if(state==ST_CHAP)n=CHAP_N;
    if(!n)return;
    if(cursor<listTop)listTop=cursor;
    if(cursor>=listTop+VISIBLE)listTop=cursor-VISIBLE+1;
    if(listTop>n-VISIBLE)listTop=max((int)0,n-VISIBLE);
}

void draw(){
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);

    switch(state){
    case ST_MENU:
        for(int i=0;i<VISIBLE&&(listTop+i)<MENU_N;i++){
            int y=14+i*16;
            if(cursor==listTop+i){u8g2.drawBox(0,i*16,128,16);u8g2.setDrawColor(0);}
            u8g2.setCursor(6,y);u8g2.print(menu[listTop+i]);u8g2.setDrawColor(1);
        }
        break;
    case ST_LIST:
        for(int i=0;i<VISIBLE&&(listTop+i)<dynBookN;i++){
            int y=14+i*16;
            if(cursor==listTop+i){u8g2.drawBox(0,i*16,128,16);u8g2.setDrawColor(0);}
            u8g2.setCursor(6,y);
            // 截取8个中文字符以内的书名
            String nm = dynBooks[listTop+i].name;
            if(nm.length()>24) nm = nm.substring(0,24);
            u8g2.print(nm.c_str());
            u8g2.setDrawColor(1);
        }
        break;
    case ST_READ:
        if(readingDynamic && dynBuf && dynLineN>0){
            char tmp[100];
            int len = dynLineLen[scroll]; if(len>99) len=99;
            memcpy(tmp, dynBuf+dynLineIdx[scroll], len); tmp[len]=0;
            u8g2.setCursor(0,14); u8g2.print(tmp);
            if(scroll+1<dynLineN){
                len = dynLineLen[scroll+1]; if(len>99) len=99;
                memcpy(tmp, dynBuf+dynLineIdx[scroll+1], len); tmp[len]=0;
                u8g2.setCursor(0,30); u8g2.print(tmp);
            }
        } else {
            u8g2.setCursor(0,14);u8g2.print(txt[scroll]);
            u8g2.setCursor(0,30);u8g2.print(txt[scroll+1]);
        }
        break;
    case ST_CHAP:
        for(int i=0;i<VISIBLE&&(listTop+i)<CHAP_N;i++){
            int y=14+i*16;
            if(cursor==listTop+i){u8g2.drawBox(0,i*16,128,16);u8g2.setDrawColor(0);}
            u8g2.setCursor(6,y);u8g2.print(chaps[listTop+i]);u8g2.setDrawColor(1);
        }
        break;
    case ST_SETTING:
        u8g2.setCursor(6,14);u8g2.print("WiFi: OFF");
        u8g2.setCursor(6,30);u8g2.print("Font: wqy16");
        break;
    case ST_WIFI:
        if(wifiOn){
            u8g2.setCursor(0,14);u8g2.print("WiFi:");u8g2.print(WIFI_SSID);
            u8g2.setCursor(0,30);u8g2.print("IP: 192.168.4.1");
        } else {
            u8g2.setCursor(6,14);u8g2.print("WiFi 已关闭");
            u8g2.setCursor(6,30);u8g2.print("按确认重新开启");
        }
        break;
    }
    u8g2.sendBuffer();
}

// ── 导航逻辑 ─────────────────────────────────────────
void confirm(){
    if(state==ST_MENU){
        prevState=state;
        if(cursor==0){
            state=ST_READ;scroll=0;
            readingDynamic=false;
        }
        else if(cursor==1){
            scanBooks();
            state=ST_LIST;cursor=listTop=0;
        }
        else if(cursor==2){state=ST_SETTING;}
        else if(cursor==3){
            if(!wifiOn) startWiFi();
            state=ST_WIFI;
        }
    }
    else if(state==ST_LIST){
        if(cursor>=0 && cursor<dynBookN){
            if(dynBooks[cursor].isDynamic){
                readingDynamic = true;
                loadDynText(dynBooks[cursor].name);
                state=ST_READ;scroll=0;
            } else {
                readingDynamic = false;
                prevState=state; state=ST_READ;scroll=0;
            }
        }
    }
    else if(state==ST_READ){
        if(!readingDynamic){
            prevState=state; state=ST_CHAP;cursor=2;listTop=0;
        }
    }
    else if(state==ST_CHAP){scroll=cursor;state=ST_READ;}
    else if(state==ST_WIFI){
        if(!wifiOn) startWiFi();
    }
    redraw=true;
}

void back(){
    if(state==ST_WIFI){
        stopWiFi();
        state=ST_MENU;cursor=listTop=0;
    }
    else if(state==ST_READ){
        if(readingDynamic){
            restoreDynText();
            state=ST_LIST;cursor=listTop=0;
        } else {
            state=prevState;if(state==ST_READ)state=ST_MENU;cursor=listTop=0;
        }
    }
    else if(state==ST_CHAP){state=ST_READ;}
    else if(state==ST_LIST){state=ST_MENU;cursor=listTop=0;}
    else if(state==ST_SETTING){state=ST_MENU;cursor=listTop=0;}
    redraw=true;
}

void togglePower(){
    powerOn=!powerOn;
    bkBtn.held=bkBtn.longTrig=false;
    if(powerOn){u8g2.setPowerSave(0);redraw=true;}
    else{
        if(wifiOn) stopWiFi();
        u8g2.clearBuffer(); u8g2.setFont(u8g2_font_wqy16_t_gb2312);
        u8g2.setCursor(26,20);u8g2.print("已关机"); u8g2.sendBuffer();
        delay(400); u8g2.setPowerSave(1);
    }
}

// ── setup / loop ─────────────────────────────────────
void setup(){
    Serial.begin(115200);
    Wire.begin(SDA, SCL);           // 硬件 I2C 指定引脚
    u8g2.begin(); u8g2.enableUTF8Print();
    Wire.setClock(800000);          // 800kHz 高速刷新
    pinMode(CLK,INPUT_PULLUP);pinMode(DT,INPUT_PULLUP);
    pinMode(SW,INPUT_PULLUP);pinMode(BACK,INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(CLK), encISR, CHANGE);
    LittleFS.begin(true); // format on first boot
    scanBooks();
    draw();
}

void loop(){
    // 处理WiFi客户端
    if(wifiOn) handleClient();

    while(Serial.available()){
        char c=Serial.read();
        if(c=='w') encVal--;
        else if(c=='s') encVal++;
        else if(c=='\r'||c=='\n'||c==' ') swBtn.trig=true;
        else if(c=='b') bkBtn.trig=true;
        else if(c=='p') bkBtn.longTrig=true;
    }
    int e=encVal;
    pollBtn(swBtn); pollBtn(bkBtn);
    if(!powerOn){
        if(bkBtn.longTrig){bkBtn.longTrig=false;togglePower();}
        delay(5); return;
    }
    static int lastEnc=0;
    if(e!=lastEnc){
        int d=e-lastEnc;lastEnc=e;int ps=scroll, pc=cursor;
        while(d!=0){int step=(d>0)?1:-1;d-=step;
            if(state==ST_READ){
                int maxScroll = readingDynamic ? dynLineN : LINE_N;
                maxScroll -= 2; if(maxScroll<0)maxScroll=0;
                scroll+=step;if(scroll<0)scroll=0;if(scroll>maxScroll)scroll=maxScroll;
            } else {
                int mc=0;
                if(state==ST_MENU)mc=MENU_N;
                else if(state==ST_LIST)mc=dynBookN;
                else if(state==ST_CHAP)mc=CHAP_N;
                if(mc>0){cursor=(cursor+step+mc)%mc;ensureVisible();}
            }
        }
        if(scroll!=ps||cursor!=pc) redraw=true;
    }
    if(swBtn.trig){swBtn.trig=false;confirm();}
    if(bkBtn.trig){bkBtn.trig=false;back();}
    if(bkBtn.longTrig){bkBtn.longTrig=false;togglePower();}
    if(redraw){redraw=false;draw();}
    delay(5);
}
