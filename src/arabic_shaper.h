#ifndef HASHWA_ARABIC_SHAPER_H
#define HASHWA_ARABIC_SHAPER_H
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace hashwa_arabic {
struct Form { uint32_t cp, iso, fin, ini, med; bool prev, next; };
inline const Form* form(uint32_t c) {
 static const Form t[] = {
 {0x621,0xFE80,0,0,0,0,0},{0x622,0xFE81,0xFE82,0,0,1,0},{0x623,0xFE83,0xFE84,0,0,1,0},{0x624,0xFE85,0xFE86,0,0,1,0},{0x625,0xFE87,0xFE88,0,0,1,0},{0x626,0xFE89,0xFE8A,0xFE8B,0xFE8C,1,1},{0x627,0xFE8D,0xFE8E,0,0,1,0},{0x628,0xFE8F,0xFE90,0xFE91,0xFE92,1,1},{0x629,0xFE93,0xFE94,0,0,1,0},{0x62A,0xFE95,0xFE96,0xFE97,0xFE98,1,1},{0x62B,0xFE99,0xFE9A,0xFE9B,0xFE9C,1,1},{0x62C,0xFE9D,0xFE9E,0xFE9F,0xFEA0,1,1},{0x62D,0xFEA1,0xFEA2,0xFEA3,0xFEA4,1,1},{0x62E,0xFEA5,0xFEA6,0xFEA7,0xFEA8,1,1},{0x62F,0xFEA9,0xFEAA,0,0,1,0},{0x630,0xFEAB,0xFEAC,0,0,1,0},{0x631,0xFEAD,0xFEAE,0,0,1,0},{0x632,0xFEAF,0xFEB0,0,0,1,0},{0x633,0xFEB1,0xFEB2,0xFEB3,0xFEB4,1,1},{0x634,0xFEB5,0xFEB6,0xFEB7,0xFEB8,1,1},{0x635,0xFEB9,0xFEBA,0xFEBB,0xFEBC,1,1},{0x636,0xFEBD,0xFEBE,0xFEBF,0xFEC0,1,1},{0x637,0xFEC1,0xFEC2,0xFEC3,0xFEC4,1,1},{0x638,0xFEC5,0xFEC6,0xFEC7,0xFEC8,1,1},{0x639,0xFEC9,0xFECA,0xFECB,0xFECC,1,1},{0x63A,0xFECD,0xFECE,0xFECF,0xFED0,1,1},{0x641,0xFED1,0xFED2,0xFED3,0xFED4,1,1},{0x642,0xFED5,0xFED6,0xFED7,0xFED8,1,1},{0x643,0xFED9,0xFEDA,0xFEDB,0xFEDC,1,1},{0x644,0xFEDD,0xFEDE,0xFEDF,0xFEE0,1,1},{0x645,0xFEE1,0xFEE2,0xFEE3,0xFEE4,1,1},{0x646,0xFEE5,0xFEE6,0xFEE7,0xFEE8,1,1},{0x647,0xFEE9,0xFEEA,0xFEEB,0xFEEC,1,1},{0x648,0xFEED,0xFEEE,0,0,1,0},{0x649,0xFEEF,0xFEF0,0,0,1,0},{0x64A,0xFEF1,0xFEF2,0xFEF3,0xFEF4,1,1}
 };
 for (const auto& x : t) {
  if (x.cp == c) return &x;
 }
 return nullptr;
}
inline bool mark(uint32_t c){return (c>=0x64B&&c<=0x65F)||c==0x670||(c>=0x6D6&&c<=0x6ED)||c==0x640;}
inline bool rtl(uint32_t c){return (c>=0x600&&c<=0x6FF)||(c>=0x750&&c<=0x77F)||(c>=0x8A0&&c<=0x8FF)||(c>=0xFB50&&c<=0xFEFF);}
inline std::vector<uint32_t> decode(const std::string&s){
 std::vector<uint32_t> o; for(size_t i=0;i<s.size();){uint8_t a=(uint8_t)s[i];uint32_t c=0xFFFD;size_t n=1;
 if(a<128)c=a; else if((a&0xE0)==0xC0&&i+1<s.size()){uint8_t b=(uint8_t)s[i+1];if((b&0xC0)==0x80){c=((a&31)<<6)|(b&63);n=c<128?1:2;if(n==1)c=0xFFFD;}}
 else if((a&0xF0)==0xE0&&i+2<s.size()){uint8_t b=(uint8_t)s[i+1],d=(uint8_t)s[i+2];if((b&0xC0)==0x80&&(d&0xC0)==0x80){c=((a&15)<<12)|((b&63)<<6)|(d&63);n=(c<2048||(c>=0xD800&&c<=0xDFFF))?1:3;if(n==1)c=0xFFFD;}}
 else if((a&0xF8)==0xF0&&i+3<s.size()){uint8_t b=(uint8_t)s[i+1],d=(uint8_t)s[i+2],e=(uint8_t)s[i+3];if((b&0xC0)==0x80&&(d&0xC0)==0x80&&(e&0xC0)==0x80){c=((a&7)<<18)|((b&63)<<12)|((d&63)<<6)|(e&63);n=(c<0x10000||c>0x10FFFF)?1:4;if(n==1)c=0xFFFD;}}
 o.push_back(c);i+=n;}return o;
}
inline std::string encode(const std::vector<uint32_t>&v){std::string o;for(uint32_t c:v){if(c<128)o+=char(c);else if(c<2048){o+=char(0xC0|(c>>6));o+=char(0x80|(c&63));}else if(c<65536&&!(c>=0xD800&&c<=0xDFFF)){o+=char(0xE0|(c>>12));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}else if(c<=0x10FFFF){o+=char(0xF0|(c>>18));o+=char(0x80|((c>>12)&63));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}else o+="\xEF\xBF\xBD";}return o;}
inline uint32_t ligature(uint32_t c,bool joined){if(c==0x622)return joined?0xFEF6:0xFEF5;if(c==0x623)return joined?0xFEF8:0xFEF7;if(c==0x625)return joined?0xFEFA:0xFEF9;if(c==0x627)return joined?0xFEFC:0xFEFB;return 0;}
inline std::vector<uint32_t> shape(const std::vector<uint32_t>&v){
 std::vector<uint32_t> o=v;
 for(size_t i=0;i<v.size();++i){if(o[i]==0||mark(v[i])||v[i]==0x640)continue;
 const Form*f=form(v[i]);if(!f)continue;size_t p=i,n=i+1;while(p&&mark(v[p-1]))--p;while(n<v.size()&&mark(v[n]))++n;
 const Form*pr=p?form(v[p-1]):nullptr;const Form*nx=n<v.size()?form(v[n]):nullptr;
 bool jp=pr&&pr->next&&f->prev, jn=nx&&f->next&&nx->prev;uint32_t z=f->iso;
 if(jp&&jn&&f->med)z=f->med;else if(jp&&f->fin)z=f->fin;else if(jn&&f->ini)z=f->ini;
 // Lam-Alef ligatures; marks remain in sequence and are retained.
 if(v[i]==0x644&&n<v.size()){uint32_t l=ligature(v[n],jp);if(l){o[i]=l;o[n]=0;}}
 else o[i]=z;
 }
 std::vector<uint32_t> compact;for(uint32_t c:o)if(c)compact.push_back(c);return compact;
}
inline std::vector<uint32_t> bidi(const std::vector<uint32_t>&v){
 std::vector<uint32_t> out,line;auto flush=[&](){struct R{std::vector<uint32_t>v;bool right;};std::vector<R>runs;
 for(size_t i=0;i<line.size();){bool d=rtl(line[i]);if(mark(line[i])&&!runs.empty())d=runs.back().right;size_t j=i+1;while(j<line.size()&&(rtl(line[j])==d||mark(line[j])))++j;R r;r.right=d;r.v.assign(line.begin()+i,line.begin()+j);if(d)std::reverse(r.v.begin(),r.v.end());runs.push_back(r);i=j;}
 for (auto i = runs.rbegin(); i != runs.rend(); ++i) {
  out.insert(out.end(), i->v.begin(), i->v.end());
 }
 line.clear();
 };
 for(uint32_t c:v){if(c=='\n'){flush();out.push_back(c);}else line.push_back(c);}flush();return out;
}
inline std::string ShapeArabicText(const std::string&s){return encode(bidi(shape(decode(s))));}
}
inline std::string ShapeArabicText(const std::string&s){return hashwa_arabic::ShapeArabicText(s);}
#endif
