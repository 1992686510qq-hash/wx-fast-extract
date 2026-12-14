#include <CommonCrypto/CommonDigest.h>
#include <sqlite3.h>
#include <zstd.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>
using namespace std; using i64=int64_t; using u64=uint64_t; using U=size_t; using sv=string_view; using str=string;
using CP=const char*; using BY=unsigned char; namespace fs=filesystem;
static str SELF; struct TS{i64 cv=0;int mk=0;bool o[5]{};};
static constexpr sv SKIP = "|weixin|filehelper|fmessage|floatbottle|medianote|newsapp|mphelper|qqmail|qmessage|"
  "tmessage|weibo|notifymessage|brandsessionholder|brandservicesessionholder|notification_messages|"
  "weixingongzhong|chatroom_session_box|"; static constexpr CP WS=" \t\r\n", TZ[5]={"状态","发起","状态","收款","退还"};
static sv csv(sqlite3_stmt* s, int c) { auto p=(CP)sqlite3_column_blob(s,c); return p?sv(p,sqlite3_column_bytes(s,c)):""; }
static void q(sqlite3* db, CP sql, auto fn) { sqlite3_stmt* s=0;
  if (!sqlite3_prepare_v2(db,sql,-1,&s,0)) { while (sqlite3_step(s)==SQLITE_ROW) fn(s); sqlite3_finalize(s); } }
static str trim(sv s) { U a=s.find_first_not_of(WS); return a<s.size()?str(s.substr(a,s.find_last_not_of(WS)-a+1)):""; }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static str md5(sv s) { BY h[16]{}; CC_MD5(s.data(),(CC_LONG)s.size(),h); str o(32,'0');
  for (int i=0; i<16; ++i) snprintf(&o[i*2], 3, "%02x", h[i]); return o; }
#pragma clang diagnostic pop
static str fmt_ts(i64 ts) { i64 t=ts+28800, z=t/86400+719468, r=(t%86400+86400)%86400;
  i64 e=(z>=0?z:z-146096)/146097, d=z-e*146097, y=(d-d/1460+d/36524-d/146096)/365, dy=d-(365*y+y/4-y/100);
  i64 mp=(5*dy+2)/153, m=mp+(mp<10?3:-9); char b[24]; snprintf(b,24,"%04lld-%02lld-%02lld %02lld:%02lld:%02lld",
    (long long)(y+e*400+(m<=2)),(long long)m,(long long)(dy-(153*mp+2)/5+1),(long long)(r/3600),(long long)(r/60%60),(long long)(r%60));
  return b; }
static auto db_guard(const fs::path& root, fs::path* snap=0) { U cnt=0; u64 h1=0,h2=0; using DI=fs::directory_iterator;
  auto ok=[](const fs::path& p){return fs::exists(p/"contact/contact.db")&&fs::exists(p/"message/message_0.db");};
  auto scan=[&](const fs::path& p){ for(auto& s:DI(p)) if(s.is_directory())
    for(auto& f:DI(s)) if(f.is_regular_file()&&f.path().extension()==".db"){u64 x=hash<str>{}(f.path().string())^
      ((u64)f.last_write_time().time_since_epoch().count()*1315423911ULL)^((u64)f.file_size()*2654435761ULL);
      ++cnt; h1^=x; h2+=x; } }; if (ok(root)) { if (snap) *snap = root; scan(root); return tuple(cnt, h1, h2); }
  for (auto& d:DI(root)) if (d.is_directory()) { auto p=d.path(); str nm=p.filename().string();
    if (snap&&nm.size()==10&&nm[4]=='-'&&ok(p)&&(snap->empty()||nm>snap->filename().string())) *snap = p; scan(p); }
  return tuple(cnt, h1, h2); }
static sqlite3* open_ro(const fs::path& p) { str u="file:"+p.string()+"?mode=ro&immutable=1"; sqlite3* db=0;
  if (!sqlite3_open_v2(u.c_str(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_URI|SQLITE_OPEN_NOMUTEX,0)&&db)
    { q(db,"PRAGMA mmap_size=268435456;",[](sqlite3_stmt*){}); return db; } return 0; }
static sv decomp(ZSTD_DCtx* dc, const void* raw, int len, i64 wct, str& buf) { if (!raw || len <= 0) return {};
  if (wct != 4 && (len < 4 || memcmp(raw, "\x28\xb5\x2f\xfd", 4))) return {(CP)raw, (U)len};
  if (auto f = ZSTD_getFrameContentSize(raw, len); f != ZSTD_CONTENTSIZE_ERROR && f != ZSTD_CONTENTSIZE_UNKNOWN &&
      f < (32u<<20)) { if (buf.size()<f) buf.resize(f);
    if (U r = ZSTD_decompressDCtx(dc, buf.data(), f, raw, len); !ZSTD_isError(r)) return {buf.data(), r}; }
  ZSTD_DCtx_reset(dc, ZSTD_reset_session_only); buf.clear(); ZSTD_inBuffer in{raw,(U)len,0}; char tmp[8192];
  for (U r=1; r && in.pos<in.size;) { ZSTD_outBuffer out{tmp,8192,0};
    if (ZSTD_isError(r=ZSTD_decompressStream(dc,&out,&in))) { ZSTD_DCtx_reset(dc,ZSTD_reset_session_only); return {}; }
    buf.append(tmp, out.pos); } return buf; }
static str cxml(sv s, bool st) { static constexpr pair<sv,char> E[]={{"&amp;",'&'},{"&lt;",'<'},{"&gt;",'>'},
  {"&quot;",'"'},{"&apos;",'\''}}; str o; bool in = 0; for (U i = 0; i < s.size(); ++i) {
    if (!in && (s.substr(i,9)=="<![CDATA[" || s.substr(i,3)=="]]>")) { i += s[i]=='<' ? 8 : 2; continue; }
    if (st && (s[i]=='<' || s[i]=='>')) { in = s[i]=='<'; continue; } if (in) continue; char c = s[i];
    if(c=='&') for(auto[k,v]:E) if(s.substr(i).starts_with(k)){c=v;i+=k.size()-1;break;} o+=c; } return trim(o); }
static str xtag(sv x, sv t) { str lo = "<"+str(t), lc = "</"+str(t)+">"; U n = x.size();
  for (U p=x.find(lo); p<n; p=x.find(lo,p+1)) if (U q=p+lo.size(); q<n&&(x[q]=='>'||(BY)x[q]<=32))
    { U g=x.find('>',q), e=g<n?x.find(lc,g+1):g; return e<n&&x[g-1]!='/'?cxml(x.substr(g+1,e-g-1),0):""; } return {}; }
static str sanitize(sv s) { str o; U n=s.size(); auto d=[&](U i){ return i<n && (unsigned)(s[i]-'0')<10; };
  auto b=[&](U i,U k,int m){ if(d(i-1)||i+k>n||d(i+k)) return 0; while(m--) if(!d(i+m)) return 0; return 1; };
  for (U i=0; i<n;) { sv r=s.substr(i); auto f=[&](U p,int a,int c){int v=(r[p]-'0')*10+r[p+1]-'0';return v>=a&&v<=c;};
    if (r.starts_with("sk-")) { U j=3; while(j<r.size()&&(isalnum((BY)r[j])||r[j]=='_'||r[j]=='-')) ++j;
      if (j >= 11) { o += "[REDACTED_KEY]"; i += j; continue; } }
    if(b(i,18,17)&&(d(i+17)||(r[17]|32)=='x')&&f(6,19,20)&&f(10,1,12)&&f(12,1,31)){o+="[REDACTED_ID]";i+=18;continue;}
    if (b(i,11,11) && r[0]=='1' && r[1]>='3' && r[1]<='9') { o += "[REDACTED_PHONE]"; i += 11; continue; }
    o += (s[i]=='\r' || s[i]=='\n') ? ' ' : s[i]; ++i; } return o; }
struct Msg { u64 key; i64 ts, cv=0; int csec=-2, sub=0; bool self=0, df=0, out=0; CP k="非文本"; str snd,txt,tid; };
struct Shard{bool grp;int di;str tbl;i64 lo,hi;vector<Msg> m;}; struct Chat{str u;vector<Shard> sh;vector<Msg> cm;};
static void decode(Msg& m, i64 lt, sv b, bool grp, sv snd, const unordered_map<str,str>& ct, int kt) {
  if (grp && lt != 10000) if (U p = b.find(":\n"); p > 0 && p < 128) { sv pf = b.substr(0, p);
    if (all_of(pf.begin(),pf.end(),[](BY c){return isalnum(c)||c=='_'||c=='@'||c=='.'||c=='-';}) &&
        (pf.starts_with("wxid_")||pf.ends_with("@openim")||ct.count(str(pf)))) { snd=pf; b.remove_prefix(p+2); } }
  str txt; auto xt=[&](sv t,sv t2=""){ str v=xtag(b,t); return v.empty()&&t2.size()?xtag(b,t2):v; }; switch (lt) {
    case 1: m.k="文本"; if (kt) txt = trim(b); break;
    case 3: case 34: case 43: case 47: m.k=lt==3?"图片":lt==34?"语音":lt==43?"视频":"表情"; if(kt)txt=str("[")+m.k+"]"; break;
    case 48: m.k="位置"; if (kt) { U p=b.find("label=\""), q=p<b.size()?b.find('"',p+7):p;
      txt = "[位置]" + (q<b.size() ? " "+cxml(b.substr(p+7,q-p-7),0) : ""); } break;
    case 50: { m.k="通话"; m.csec=-1; str ms=xt("msg"); if(ms.empty()) ms=cxml(b,1); if(kt) txt="[通话] "+ms;
      if (U p=min(ms.find("通话时长"),ms.find("通话中断")); p<ms.size()&&(p=ms.find_first_of("0123456789",p))<ms.size())
        {int a=0,x=0,c=0,n=sscanf(ms.c_str()+p,"%d:%d:%d",&a,&x,&c);if(n>=2)m.csec=n==3?a*3600+x*60+c:a*60+x;} break; }
    case 10000: case 266287972401: { bool sy=lt==10000; snd = m.k = sy ? "系统" : "拍一拍";
      if(kt) { str t=sy?"":xt("title"); txt=(sy?"":"[拍一拍] ")+(t.empty()?cxml(b,1):t); } break; }
    case 244813135921: { m.k="引用回复"; if(kt) { str rf=xt("refermsg"), rc=xtag(rf,"content");
      if(rc.starts_with("<")) rc="[非文本]"; U l=min<U>(rc.size(),90); while(l<rc.size()&&(rc[l]&0xC0)==0x80) --l;
      txt = xt("title") + " ↳ " + xtag(rf,"displayname") + "：" + rc.substr(0, l); } break; }
    case 8589934592049: { m.k="转账"; str fd=xt("feedesc","des"), tid=xt("transferid","transcationid");
      U i=fd.find_first_of("0123456789."); m.cv=i<fd.size()?(i64)(strtod(fd.c_str()+i,0)*100.0+0.5):0;
      str py=xt("payer_username"), rc=xt("receiver_username"); m.sub=atoi(xt("paysubtype").c_str());
      m.out=m.sub==1?(grp?(py==SELF||snd==SELF):snd==SELF):(m.sub==3?!(grp?(rc==SELF||snd==SELF):snd==SELF):snd!=SELF);
      if(!grp||snd==SELF||py==SELF||rc==SELF) m.tid=tid.size()?tid:"notid_"+to_string(m.ts)+"_"+to_string(m.cv);
      if(kt){char s[64];snprintf(s,64,"[转账·%s] %.2f 元",TZ[m.sub>0&&m.sub<5?m.sub:0],m.cv/100.0);txt=s;} break; }
    default: { str t=xt("title"); if(lt==25769803825) m.k="文件"; else if(lt==81604378673&&!t.empty()) m.k="合并转发";
      else if(!t.empty()){for(CP k:{"帮我付","帮Ta付","代付","帮付"})if(t.find(k)<str::npos)m.df=1;m.k=m.df?"代付":"卡片/链接";}
      if (kt) txt = str("[") + m.k + "]" + (t.empty() && lt!=25769803825 ? "" : " " + t); } }
  m.self = !SELF.empty() && (snd == SELF); if (kt) { m.snd = str(snd); m.txt = sanitize(txt); } }
int main(int ac, char** av) { auto t0 = chrono::steady_clock::now();
  sqlite3_config(SQLITE_CONFIG_MEMSTATUS, 0); if (sqlite3_initialize() != SQLITE_OK) return 1;
  int md=0; str tgt, fmt="txt"; fs::path root, snap, out_p, odir;
  if (CP e = getenv("WX_BACKUP_DIR")) root = e; if (CP e = getenv("WX_SELF_WXID")) SELF = e;
  for (int i=1; i<ac; ++i) { sv a=av[i]; if(a=="--stats") md=0; else if(a=="-h"||a=="--help") root.clear();
    else if(i+1<ac) { CP w=av[++i]; if(a=="--export") md=1,tgt=w; else if(a=="--export-all") md=2,odir=w;
      else if(a=="--fmt") fmt=w; else if(a=="--out") out_p=w; else if(a=="--backup") root=w;
      else if(a=="--self") SELF=w; } }
  if (root.empty() || !fs::exists(root)) { fprintf(stderr, "Usage: wx_core --backup <dir> [--self <wxid>] "
    "[--stats | --export <name|wxid> [--out <file>] | --export-all <dir>] [--fmt txt|jsonl|md]\n"); return 1; }
  auto g0=db_guard(root,&snap); if(snap.empty()) return 1; unordered_map<str,str> ct, md5u;
  vector<fs::path> mdbs; for (auto& f : fs::directory_iterator(snap/"message")) if (f.is_regular_file()) {
    str fn = f.path().filename().string(); if (fn.starts_with("message_") && fn.ends_with(".db")) mdbs.push_back(f.path()); }
  sort(mdbs.begin(), mdbs.end(), greater<>()); vector<unordered_map<i64,str>> i2n(mdbs.size());
  unordered_map<str,Chat> cmap; auto nm=[&](const str& u){ auto i=ct.find(u); return i==ct.end() ? u : i->second; };
  if (auto* db = open_ro(snap/"contact/contact.db")) { q(db,"SELECT username,remark,nick_name FROM contact",[&](sqlite3_stmt* s){
    str u=trim(csv(s,0)),r=trim(csv(s,1)),n=trim(csv(s,2)); if(u.size())ct[u]=r.size()?r:(n.size()?n:u),md5u[md5(u)]=u;
  }); sqlite3_close(db); } for (int d=0; d<(int)mdbs.size(); ++d) if (auto* db = open_ro(mdbs[d])) {
    q(db,"SELECT rowid,user_name FROM Name2Id",[&](sqlite3_stmt* s){str u(csv(s,1));i2n[d][sqlite3_column_int64(s,0)]=u;md5u[md5(u)]=u;});
    q(db,"SELECT name,seq FROM sqlite_sequence WHERE name LIKE 'Msg_%'",[&](sqlite3_stmt* s){ str t(csv(s,0));
      auto i=md5u.find(t.substr(4)); if(i==md5u.end()) return; auto& u=i->second; bool g=u.ends_with("@chatroom");
      if(u.starts_with("gh_")||SKIP.find("|"+u+"|")<sv::npos||(md==1&&u!=tgt&&nm(u).find(tgt)==str::npos)) return;
      for(i64 l=1,m=sqlite3_column_int64(s,1);l<=m;l+=4000) cmap[u].sh.push_back({g,d,t,l,min(m,l+3999)}); }); sqlite3_close(db); }
  vector<Chat*> chats; vector<Shard*> jobs; for (auto& [u, c] : cmap) { c.u = u; chats.push_back(&c);
    for (auto& s : c.sh) jobs.push_back(&s); }
  sort(jobs.begin(), jobs.end(), [](Shard* a, Shard* b){ return (a->hi-a->lo) > (b->hi-b->lo); });
  atomic<U> nxt{0}, mci{0}; atomic_flag glk = ATOMIC_FLAG_INIT; i64 G[16]{}; if (md==2) fs::create_directories(odir);
  U nth = max<U>(1, thread::hardware_concurrency());
  auto par = [&](U n, auto fn){ vector<thread> ps; for(U w=0; w<min<U>(nth,max<U>(1,n)); ++w) ps.emplace_back(fn);
    for (auto& t : ps) t.join(); };
  par(jobs.size(), [&]() { vector<sqlite3*> db(mdbs.size()); for(U i=0;i<mdbs.size();++i) db[i]=open_ro(mdbs[i]);
    ZSTD_DCtx* dc=ZSTD_createDCtx(); str zb; zb.reserve(65536);
    for (U qi=nxt++; qi<jobs.size(); qi=nxt++) { auto& sh=*jobs[qi]; sh.m.reserve(512); auto& im=i2n[sh.di];
      str sql="SELECT server_id,local_type,real_sender_id,create_time,message_content,WCDB_CT_message_content"
        " FROM ["+sh.tbl+"] WHERE local_id BETWEEN "+to_string(sh.lo)+" AND "+to_string(sh.hi);
      q(db[sh.di], sql.c_str(), [&](sqlite3_stmt* s) { i64 srv=sqlite3_column_int64(s,0), lt=sqlite3_column_int64(s,1),
        rs=sqlite3_column_int64(s,2), ts=sqlite3_column_int64(s,3); int rl=sqlite3_column_bytes(s,4);
        u64 k=srv?(u64)srv:((1ULL<<63)|((u64)ts*1315423911ULL^((u64)rs<<17)^(u64)lt^((u64)rl<<33)));
        auto raw=(!sh.grp&&(lt==3||lt==34||lt==43||lt==47)||!md&&lt==10000)?sv{}:decomp(dc,sqlite3_column_blob(s,4),rl,sqlite3_column_int64(s,5),zb);
        auto it=im.find(rs); sh.m.push_back(Msg{k,ts}); decode(sh.m.back(),lt,raw,sh.grp,it!=im.end()?sv(it->second):"",ct,md); }); }
    ZSTD_freeDCtx(dc); for(auto* d:db) if(d) sqlite3_close(d); });
  auto wchat=[&](Chat& c,fs::path p){ str b=fmt=="md"?"# "+sanitize(nm(c.u))+" ("+to_string(c.cm.size())+" 条)\n\n":"";
    auto je = [](sv s){ str o; for(BY x:s){if(x=='"'||x=='\\')o+='\\'; if(x>=32)o+=(char)x;} return o; };
    for (auto& m : c.cm) { str sn = m.self ? "我" : sanitize(nm(m.snd)), t8 = fmt_ts(m.ts);
      if (fmt=="jsonl") b += "{\"t8\":\""+t8+"\",\"sender\":\""+je(sn)+"\",\"is_self\":"+(m.self?"true":"false")+
        ",\"kind\":\""+m.k+"\",\"text\":\""+je(m.txt)+"\"}\n";
      else b += (fmt=="md" ? "- **"+t8+"** `"+sn+"`: " : "["+t8+"] "+sn+": ") + m.txt + "\n"; }
    if(FILE* f=p.empty()?stdout:fopen(p.c_str(),"wb")){fwrite(b.data(),1,b.size(),f);if(f!=stdout)fclose(f);} };
  par(chats.size(), [&]() { unordered_map<u64,char> seen; unordered_map<str,TS> txl; i64 L[16]{};
    for (U c=mci++; c<chats.size(); c=mci++) { auto& ch=*chats[c]; seen.clear(); txl.clear(); i64 ltm=0;
      for (auto& sh : ch.sh) for (auto& m : sh.m) if (seen.emplace(m.key, 1).second) if (md) ch.cm.push_back(move(m));
      else { ++ltm; L[2]+=m.self; L[6]+=m.df; L[3]+=m.csec>=-1; L[4]+=m.csec>=0; L[5]+=max(0,m.csec);
        if(m.tid.size()){auto& t=txl[m.tid];if(!t.cv)t.cv=m.cv;t.mk|=1<<m.sub;if(m.sub>=0&&m.sub<5)t.o[m.sub]=m.out;} }
      if (!md && ltm) { ++L[0]; L[1]+=ltm; L[7]+=(i64)txl.size(); for (auto& [k,s] : txl) {
        int o=(s.mk&2)?s.o[1]:((s.mk&8)?s.o[3]:s.o[4]), b=(s.mk&16)?12:((s.mk&8)?(o?10:8):14); ++L[b]; L[b+1]+=s.cv; } }
      else if (md && !ch.cm.empty()) { stable_sort(ch.cm.begin(), ch.cm.end(), [](const Msg& a, const Msg& b){ return a.ts < b.ts; });
        if (md==2) { str fn=sanitize(nm(ch.u)+"_"+ch.u)+"."+fmt; for(char& x:fn) if(sv("<>:\"/\\|?*").find(x)<9||(BY)x<32) x='_';
          wchat(ch, odir/fn); } } }
    while (glk.test_and_set()); for (int i=0; i<16; ++i) G[i]+=L[i]; glk.clear(); });
  if (db_guard(root)!=g0) return 2; double ms=chrono::duration<double,milli>(chrono::steady_clock::now()-t0).count();
  if (!md) printf("{\"snapshot\":\"%s\",\"valid_chats\":%lld,\"total_messages\":%lld,\"self_messages\":%lld,"
    "\"transfers\":{\"unique_tx\":%lld,\"settled_in_cnt\":%lld,\"settled_in_sum\":%.2f,\"settled_out_cnt\":%lld,"
    "\"settled_out_sum\":%.2f,\"settled_net\":%.2f,\"refunded_cnt\":%lld,\"refunded_sum\":%.2f,\"unpaired_cnt\":%lld,"
    "\"unpaired_sum\":%.2f,\"daifu_cards\":%lld},\"calls\":{\"total\":%lld,\"connected\":%lld,\"minutes\":%.1f},"
    "\"db_files_verified\":%zu,\"elapsed_ms\":%.2f}\n",snap.filename().string().c_str(),(long long)G[0],(long long)G[1],
    (long long)G[2],(long long)G[7],(long long)G[8],G[9]/1e2,(long long)G[10],G[11]/1e2,(G[9]-G[11])/1e2,(long long)G[12],
    G[13]/1e2,(long long)G[14],G[15]/1e2,(long long)G[6],(long long)G[3],(long long)G[4],G[5]/60.,get<0>(g0),ms);
  else if (md==1) { Chat* b=0; auto sc=[&](Chat* c){ return pair(c->u==tgt||nm(c->u)==tgt, c->cm.size()); };
    for (auto* c : chats) if (!c->cm.empty() && (!b || sc(c) > sc(b))) b = c; if (!b) return 1;
    wchat(*b, out_p); } else printf("Exported %zu chats in %.2f ms\n", chats.size(), ms); return 0; }
