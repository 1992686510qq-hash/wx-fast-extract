#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <thread>
#include <unordered_map>
using namespace std; using i64=int64_t; using u64=uint64_t; using U=size_t; using sv=string_view; using str=string;
using VP=void*; using CV=const void*; using CP=const char*; namespace fs=filesystem; struct ZB{VP p;U n,pos;};
static HMODULE ld(CP n, CP ek, CP fb, bool py) { if (auto h = LoadLibraryA(n)) return h; char e[MAX_PATH]{};
  if (GetEnvironmentVariableA(ek, e, MAX_PATH)) if (auto h = LoadLibraryA(e)) return h;
  if (py && GetEnvironmentVariableA("LOCALAPPDATA", e, MAX_PATH)) if (fs::path p=fs::path(e)/"Programs/Python";
    fs::exists(p)) for (auto& d:fs::directory_iterator(p)) if (auto q=d.path()/"DLLs"/n; fs::exists(q))
      if (auto h = LoadLibraryW(q.c_str())) return h; return fb ? LoadLibraryA(fb) : 0; }
static auto h3 = ld("sqlite3.dll","WX_SQLITE3_DLL",0,1), hb = LoadLibraryA("bcrypt.dll");
static auto hz = ld("libzstd.dll","WX_ZSTD_DLL",R"(C:\Program Files\Git\mingw64\bin\libzstd.dll)",0);
#define S(v,n,R,A) static R(*v)A = h3 ? (R(*)A)GetProcAddress(h3, "sqlite3_"#n) : 0
#define Z(v,n,R,A) static R(*v)A = hz ? (R(*)A)GetProcAddress(hz, "ZSTD_"#n) : 0
S(s_cfg,config,int,(int,...)); S(s_ini,initialize,int,()); S(s_cls,close,int,(VP)); S(s_stp,step,int,(VP));
S(s_opn,open_v2,int,(CP,VP*,int,CP)); S(s_prp,prepare_v2,int,(VP,CP,int,VP*,CP*)); S(s_fin,finalize,int,(VP));
S(s_i64,column_int64,i64,(VP,int)); S(s_b,column_bytes,int,(VP,int)); S(s_blb,column_blob,CV,(VP,int));
Z(z_new,createDCtx,VP,()); Z(z_free,freeDCtx,U,(VP)); Z(z_rst,DCtx_reset,U,(VP,int)); static VP g_md5;
Z(z_fcs,getFrameContentSize,U,(CV,U));Z(z_dec,decompressDCtx,U,(VP,VP,U,CV,U));Z(z_dst,decompressStream,U,(VP,ZB*,ZB*));
static auto bc_o=(LONG(*)(VP*,const wchar_t*,const wchar_t*,ULONG))GetProcAddress(hb,"BCryptOpenAlgorithmProvider");
static auto bc_h=(LONG(*)(VP,BYTE*,ULONG,BYTE*,ULONG,BYTE*,ULONG))GetProcAddress(hb,"BCryptHash");
static str SELF; struct TS{i64 cv=0;int mk=0;bool o[5]{};};
static constexpr sv SKIP = "|weixin|filehelper|fmessage|floatbottle|medianote|newsapp|mphelper|qqmail|qmessage|"
  "tmessage|weibo|notifymessage|brandsessionholder|brandservicesessionholder|notification_messages|"
  "weixingongzhong|chatroom_session_box|"; static constexpr CP WS=" \t\r\n", TZ[5]={"状态","发起","状态","收款","退还"};
static str p2u8(const fs::path& p) { auto u = p.u8string(); return {(CP)u.data(), u.size()}; }
static sv csv(VP s, int c) { auto p = (CP)s_blb(s, c); return p ? sv(p, s_b(s, c)) : ""; }
static void q(VP db, CP sql, auto fn) { VP s=0; if(!s_prp(db,sql,-1,&s,0)){while(s_stp(s)==100)fn(s);s_fin(s);} }
static str trim(sv s) { U a=s.find_first_not_of(WS); return a<s.size()?str(s.substr(a,s.find_last_not_of(WS)-a+1)):""; }
static str md5(sv s) { BYTE h[16]{}; bc_h(g_md5,0,0,(BYTE*)s.data(),(ULONG)s.size(),h,16); str o(32,'0');
  for (int i = 0; i < 16; ++i) snprintf(&o[i*2], 3, "%02x", h[i]); return o; }
static str fmt_ts(i64 ts) { i64 t=ts+28800, z=t/86400+719468, r=(t%86400+86400)%86400;
  i64 e=(z>=0?z:z-146096)/146097, d=z-e*146097, y=(d-d/1460+d/36524-d/146096)/365, dy=d-(365*y+y/4-y/100);
  i64 mp=(5*dy+2)/153, m=mp+(mp<10?3:-9); char b[24]; snprintf(b,24,"%04lld-%02lld-%02lld %02lld:%02lld:%02lld",
    y+e*400+(m<=2), m, dy-(153*mp+2)/5+1, r/3600, r/60%60, r%60); return b; }
static auto db_guard(const fs::path& root, fs::path* snap=0) { U cnt=0; u64 h1=0,h2=0; using DI=fs::directory_iterator;
  auto ok=[](const fs::path& p){return fs::exists(p/"contact/contact.db")&&fs::exists(p/"message/message_0.db");};
  auto scan=[&](const fs::path& p){ for(auto& s:DI(p)) if(s.is_directory())
    for(auto& f:DI(s)) if(f.is_regular_file()&&f.path().extension()==L".db"){u64 x=hash<wstring>{}(f.path().wstring())^
      ((u64)f.last_write_time().time_since_epoch().count()*1315423911ULL)^((u64)f.file_size()*2654435761ULL);
      ++cnt; h1^=x; h2+=x; } }; if (ok(root)) { if (snap) *snap = root; scan(root); return tuple(cnt, h1, h2); }
  for (auto& d:DI(root)) if (d.is_directory()) { auto p=d.path(); str nm=p2u8(p.filename());
    if (snap&&nm.size()==10&&nm[4]=='-'&&ok(p)&&(snap->empty()||nm>p2u8(snap->filename()))) *snap = p; scan(p); }
  return tuple(cnt, h1, h2); }
static VP open_ro(const fs::path& p) { str u="file:"+p2u8(p)+"?mode=ro&immutable=1"; ranges::replace(u,'\\','/');
  VP db=0; if(!s_opn(u.c_str(),&db,0x8041,0)&&db){q(db,"PRAGMA mmap_size=268435456;",[](VP){});return db;} return 0; }
static sv decomp(VP dc, CV raw, int len, i64 wct, str& buf) { if (!raw || len <= 0) return {};
  if (wct != 4 && (len < 4 || memcmp(raw, "\x28\xb5\x2f\xfd", 4))) return {(CP)raw, (U)len};
  if (U f = z_fcs(raw, len); f < (U)-2 && f < (32u<<20)) { if (buf.size()<f) buf.resize(f);
    if (U r = z_dec(dc, buf.data(), f, raw, len); r <= (U)-128) return {buf.data(), r}; }
  z_rst(dc,1); buf.clear(); ZB in{(VP)raw,(U)len,0}; char tmp[8192]; for (U r=1; r && in.pos<in.n;) {
    ZB out{tmp,8192,0}; if((r=z_dst(dc,&out,&in))>(U)-128){z_rst(dc,1);return {};} buf.append(tmp,out.pos);}return buf;}
static str cxml(sv s, bool st) { static constexpr pair<sv,char> E[]={{"&amp;",'&'},{"&lt;",'<'},{"&gt;",'>'},
  {"&quot;",'"'},{"&apos;",'\''}}; str o; bool in = 0; for (U i = 0; i < s.size(); ++i) {
    if (!in && (s.substr(i,9)=="<![CDATA[" || s.substr(i,3)=="]]>")) { i += s[i]=='<' ? 8 : 2; continue; }
    if (st && (s[i]=='<' || s[i]=='>')) { in = s[i]=='<'; continue; } if (in) continue; char c = s[i];
    if(c=='&') for(auto[k,v]:E) if(s.substr(i).starts_with(k)){c=v;i+=k.size()-1;break;} o+=c; } return trim(o); }
static str xtag(sv x, sv t) { str lo = "<"+str(t), lc = "</"+str(t)+">"; U n = x.size();
  for (U p=x.find(lo); p<n; p=x.find(lo,p+1)) if (U q=p+lo.size(); q<n&&(x[q]=='>'||x[q]<=32))
    { U g=x.find('>',q), e=g<n?x.find(lc,g+1):g; return e<n&&x[g-1]!='/'?cxml(x.substr(g+1,e-g-1),0):""; } return {}; }
static str sanitize(sv s) { str o; U n=s.size(); auto d=[&](U i){ return i<n && (unsigned)(s[i]-'0')<10; };
  auto b=[&](U i,U k,int m){ if(d(i-1)||i+k>n||d(i+k)) return 0; while(m--) if(!d(i+m)) return 0; return 1; };
  for (U i=0; i<n;) { sv r=s.substr(i); auto f=[&](U p,int a,int c){int v=(r[p]-'0')*10+r[p+1]-'0';return v>=a&&v<=c;};
    if (r.starts_with("sk-")) { U j=3; while(j<r.size()&&(isalnum((BYTE)r[j])||r[j]=='_'||r[j]=='-')) ++j;
      if (j >= 11) { o += "[REDACTED_KEY]"; i += j; continue; } }
    if(b(i,18,17)&&(d(i+17)||(r[17]|32)=='x')&&f(6,19,20)&&f(10,1,12)&&f(12,1,31)){o+="[REDACTED_ID]";i+=18;continue;}
    if (b(i,11,11) && r[0]=='1' && r[1]>='3' && r[1]<='9') { o += "[REDACTED_PHONE]"; i += 11; continue; }
    o += (s[i]=='\r' || s[i]=='\n') ? ' ' : s[i]; ++i; } return o; }
struct Msg { u64 key; i64 ts, cv=0; int csec=-2, sub=0; bool self=0, df=0, out=0; CP k="非文本"; str snd,txt,tid; };
struct Shard{bool grp;int di;str tbl;i64 lo,hi;vector<Msg> m;}; struct Chat{str u;vector<Shard> sh;vector<Msg> cm;};
static void decode(Msg& m, i64 lt, sv b, bool grp, sv snd, const unordered_map<str,str>& ct, int kt) {
  if (grp && lt != 10000) if (U p = b.find(":\n"); p > 0 && p < 128) { sv pf = b.substr(0, p);
    if (ranges::all_of(pf,[](BYTE c){return isalnum(c)||c=='_'||c=='@'||c=='.'||c=='-';}) &&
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
int wmain(int ac, wchar_t** av) { SetConsoleOutputCP(CP_UTF8); auto t0 = chrono::steady_clock::now();
  if (!s_ini||!s_opn||!z_dec||!bc_h||(s_cfg&&s_cfg(9,0),s_ini())||bc_o(&g_md5,L"MD5",0,0)) return 1;
  int md=0; str tgt, fmt="txt"; fs::path root, snap, out_p, odir; char eb[MAX_PATH]{};
  if (GetEnvironmentVariableA("WX_BACKUP_DIR", eb, MAX_PATH)) root = fs::path(u8string_view((const char8_t*)eb));
  if (GetEnvironmentVariableA("WX_SELF_WXID", eb, MAX_PATH)) SELF = eb;
  for (int i=1; i<ac; ++i) { str a=p2u8(av[i]); if(a=="--stats") md=0; else if(a=="-h"||a=="--help") root.clear();
    else if(i+1<ac) { auto w=av[++i]; if(a=="--export") md=1,tgt=p2u8(w); else if(a=="--export-all") md=2,odir=w;
      else if(a=="--fmt") fmt=p2u8(w); else if(a=="--out") out_p=w; else if(a=="--backup") root=w;
      else if(a=="--self") SELF=p2u8(w); } }
  if (root.empty() || !fs::exists(root)) { fprintf(stderr, "Usage: wx_core --backup <dir> [--self <wxid>] "
    "[--stats | --export <name|wxid> [--out <file>] | --export-all <dir>] [--fmt txt|jsonl|md]\n"); return 1; }
  auto g0=db_guard(root,&snap); if(snap.empty()) return 1; unordered_map<str,str> ct, md5u;
  vector<fs::path> mdbs; for (auto& f : fs::directory_iterator(snap/"message")) if (f.is_regular_file()) {
    str fn = p2u8(f.path().filename()); if (fn.starts_with("message_") && fn.ends_with(".db")) mdbs.push_back(f.path()); }
  ranges::sort(mdbs, greater{}); vector<unordered_map<i64,str>> i2n(mdbs.size());
  unordered_map<str,Chat> cmap; auto nm=[&](const str& u){ auto i=ct.find(u); return i==ct.end() ? u : i->second; };
  if (VP db = open_ro(snap/"contact/contact.db")) { q(db,"SELECT username,remark,nick_name FROM contact",[&](VP s){
    str u=trim(csv(s,0)),r=trim(csv(s,1)),n=trim(csv(s,2)); if(u.size())ct[u]=r.size()?r:(n.size()?n:u),md5u[md5(u)]=u;
  }); s_cls(db); } for (int d=0; d<(int)mdbs.size(); ++d) if (VP db = open_ro(mdbs[d])) {
    q(db,"SELECT rowid,user_name FROM Name2Id",[&](VP s){str u(csv(s,1));i2n[d][s_i64(s,0)]=u;md5u[md5(u)]=u;});
    q(db,"SELECT name,seq FROM sqlite_sequence WHERE name LIKE 'Msg_%'",[&](VP s){ str t(csv(s,0));
      auto i=md5u.find(t.substr(4)); if(i==md5u.end()) return; auto& u=i->second; bool g=u.ends_with("@chatroom");
      if(u.starts_with("gh_")||SKIP.find("|"+u+"|")<sv::npos||(md==1&&u!=tgt&&nm(u).find(tgt)==str::npos)) return;
      for(i64 l=1,m=s_i64(s,1);l<=m;l+=4000) cmap[u].sh.push_back({g,d,t,l,min(m,l+3999)}); }); s_cls(db); }
  vector<Chat*> chats; vector<Shard*> jobs; for (auto& [u, c] : cmap) { c.u = u; chats.push_back(&c);
    for (auto& s : c.sh) jobs.push_back(&s); } ranges::sort(jobs, greater{}, [](Shard* s){ return s->hi-s->lo; });
  atomic<U> nxt{0}, mci{0}; atomic_flag glk{}; i64 G[16]{}; if (md==2) fs::create_directories(odir);
  auto par = [](U n, auto fn){ vector<jthread> ps; for(U w=0; w<min<U>(24,max<U>(1,n)); ++w) ps.emplace_back(fn); };
  par(jobs.size(), [&]() { vector<VP> db(mdbs.size()); for(U i=0;i<mdbs.size();++i) db[i]=open_ro(mdbs[i]);
    VP dc=z_new(); str zb; zb.reserve(65536);
    for (U qi=nxt++; qi<jobs.size(); qi=nxt++) { auto& sh=*jobs[qi]; sh.m.reserve(512); auto& im=i2n[sh.di];
      str sql="SELECT server_id,local_type,real_sender_id,create_time,message_content,WCDB_CT_message_content"
        " FROM ["+sh.tbl+"] WHERE local_id BETWEEN "+to_string(sh.lo)+" AND "+to_string(sh.hi);
      q(db[sh.di], sql.c_str(), [&](VP s) { i64 srv=s_i64(s,0), lt=s_i64(s,1), rs=s_i64(s,2), ts=s_i64(s,3);
        int rl=s_b(s,4); u64 k=srv?(u64)srv:((1ULL<<63)|((u64)ts*1315423911ULL^((u64)rs<<17)^(u64)lt^((u64)rl<<33)));
        auto raw=(!sh.grp&&(lt==3||lt==34||lt==43||lt==47)||!md&&lt==10000)?sv{}:decomp(dc,s_blb(s,4),rl,s_i64(s,5),zb);
        auto it=im.find(rs); decode(sh.m.emplace_back(k,ts),lt,raw,sh.grp,it!=im.end()?sv(it->second):"",ct,md); }); }
    z_free(dc); for(VP d:db) if(d) s_cls(d); });
  auto wchat=[&](Chat& c,fs::path p){ str b=fmt=="md"?"# "+sanitize(nm(c.u))+" ("+to_string(c.cm.size())+" 条)\n\n":"";
    auto je = [](sv s){ str o; for(BYTE x:s){if(x=='"'||x=='\\')o+='\\'; if(x>=32)o+=(char)x;} return o; };
    for (auto& m : c.cm) { str sn = m.self ? "我" : sanitize(nm(m.snd)), t8 = fmt_ts(m.ts);
      if (fmt=="jsonl") b += "{\"t8\":\""+t8+"\",\"sender\":\""+je(sn)+"\",\"is_self\":"+(m.self?"true":"false")+
        ",\"kind\":\""+m.k+"\",\"text\":\""+je(m.txt)+"\"}\n";
      else b += (fmt=="md" ? "- **"+t8+"** `"+sn+"`: " : "["+t8+"] "+sn+": ") + m.txt + "\n"; }
    if(FILE* f=p.empty()?stdout:_wfopen(p.c_str(),L"wb")){fwrite(b.data(),1,b.size(),f);if(f!=stdout)fclose(f);} };
  par(chats.size(), [&]() { unordered_map<u64,char> seen; unordered_map<str,TS> txl; i64 L[16]{};
    for (U c=mci++; c<chats.size(); c=mci++) { auto& ch=*chats[c]; seen.clear(); txl.clear(); i64 ltm=0;
      for (auto& sh : ch.sh) for (auto& m : sh.m) if (seen.emplace(m.key, 1).second) if (md) ch.cm.push_back(move(m));
      else { ++ltm; L[2]+=m.self; L[6]+=m.df; L[3]+=m.csec>=-1; L[4]+=m.csec>=0; L[5]+=max(0,m.csec);
        if(m.tid.size()){auto& t=txl[m.tid];if(!t.cv)t.cv=m.cv;t.mk|=1<<m.sub;if(m.sub>=0&&m.sub<5)t.o[m.sub]=m.out;} }
      if (!md && ltm) { ++L[0]; L[1]+=ltm; L[7]+=(i64)txl.size(); for (auto& [k,s] : txl) {
        int o=(s.mk&2)?s.o[1]:((s.mk&8)?s.o[3]:s.o[4]), b=(s.mk&16)?12:((s.mk&8)?(o?10:8):14); ++L[b]; L[b+1]+=s.cv; } }
      else if (md && !ch.cm.empty()) { ranges::stable_sort(ch.cm, {}, &Msg::ts); if (md==2) {
        str fn=sanitize(nm(ch.u)+"_"+ch.u)+"."+fmt; for(char& x:fn) if(sv("<>:\"/\\|?*").find(x)<9||(BYTE)x<32) x='_';
        wchat(ch, odir/fs::path(u8string_view((const char8_t*)fn.data(), fn.size()))); } } }
    while (glk.test_and_set()); for (int i=0; i<16; ++i) G[i]+=L[i]; glk.clear(); });
  if (db_guard(root)!=g0) return 2; double ms=chrono::duration<double,milli>(chrono::steady_clock::now()-t0).count();
  if (!md) printf("{\"snapshot\":\"%s\",\"valid_chats\":%lld,\"total_messages\":%lld,\"self_messages\":%lld,"
    "\"transfers\":{\"unique_tx\":%lld,\"settled_in_cnt\":%lld,\"settled_in_sum\":%.2f,\"settled_out_cnt\":%lld,"
    "\"settled_out_sum\":%.2f,\"settled_net\":%.2f,\"refunded_cnt\":%lld,\"refunded_sum\":%.2f,\"unpaired_cnt\":%lld,"
    "\"unpaired_sum\":%.2f,\"daifu_cards\":%lld},\"calls\":{\"total\":%lld,\"connected\":%lld,\"minutes\":%.1f},"
    "\"db_files_verified\":%zu,\"elapsed_ms\":%.2f}\n",p2u8(snap.filename()).c_str(),G[0],G[1],G[2],G[7],G[8],G[9]/1e2,
    G[10],G[11]/1e2,(G[9]-G[11])/1e2,G[12],G[13]/1e2,G[14],G[15]/1e2,G[6],G[3],G[4],G[5]/60.,get<0>(g0),ms);
  else if (md==1) { Chat* b=0; auto sc=[&](Chat* c){ return pair(c->u==tgt||nm(c->u)==tgt, c->cm.size()); };
    for (auto* c : chats) if (!c->cm.empty() && (!b || sc(c) > sc(b))) b = c; if (!b) return 1;
    wchat(*b, out_p); } else printf("Exported %zu chats in %.2f ms\n", chats.size(), ms); return 0; }
