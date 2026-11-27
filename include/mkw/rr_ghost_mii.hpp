#pragma once
// A ghost's Mii (RKG +0x3C: the racer's Wii Mii, RFLCharData, 0x4A bytes,
// big-endian; +0x86 its CRC-16), shown as retail and Retro Rewind show a Mii
// ghost: GhostManager.cpp LoadAllGhosts -> playerMiis.LoadMii(&rkg.header.miiData).
// The port draws Miis from the 3DS format (libCFL), so the Wii fields go to
// their 3DS places as the 3DS imports a Wii Mii: the part and colour indices
// are the same (the 3DS kept the Wii's as the first of its own; the port's
// RFL head path, mii_head.cpp nativeMiiHeadSpec, relies on it), the stretch
// fields the Wii lacks take their neutral 3, and the Wii's one face feature
// becomes the 3DS wrinkles or makeup.
#include <mkw/mii_body.hpp>
#include <array>
#include <cstdint>
#include <cstring>
namespace mkw {
// The race's racers other than the local one that draw as a Mii (a Mii ghost):
// [player][0]==3 when set, with its name; main.cpp fills them per race.
inline std::array<NativeMii,12> raceRacerMii{};
inline std::array<std::array<std::uint16_t,10>,12> raceRacerMiiName{};
inline bool wiiMiiToNative(const std::uint8_t* w,NativeMii& out,std::array<std::uint16_t,10>* name=nullptr){
 auto be16=[&](unsigned o){return unsigned(w[o])<<8|w[o+1];};
 auto be32=[&](unsigned o){return std::uint32_t(be16(o))<<16|be16(o+2);};
 auto f16=[&](unsigned o,unsigned hi,unsigned n){return (be16(o)>>(hi+1-n))&((1u<<n)-1);};
 auto f32=[&](unsigned o,unsigned hi,unsigned n){return unsigned((be32(o)>>(hi+1-n))&((1u<<n)-1));};
 bool any=false;for(unsigned i=0;i<0x4a;++i)any|=w[i]!=0;
 if(!any||!be16(2))return false; // no Mii, or no name
 const unsigned female=f16(0,14,1),month=f16(0,13,4),day=f16(0,9,5),favorite=f16(0,4,4);
 const unsigned faceShape=f16(0x20,15,3),skin=f16(0x20,12,3),feature=f16(0x20,9,4);
 const unsigned hair=f16(0x22,15,7),hairColor=f16(0x22,8,3),hairPart=f16(0x22,5,1);
 const unsigned browType=f32(0x24,31,5),browRotation=f32(0x24,25,4),browColor=f32(0x24,15,3),browSize=f32(0x24,12,4),browY=f32(0x24,8,5),browX=f32(0x24,3,4);
 const unsigned eyeType=f32(0x28,31,6),eyeRotation=f32(0x28,23,3),eyeY=f32(0x28,20,5),eyeColor=f32(0x28,15,3),eyeSize=f32(0x28,11,3),eyeX=f32(0x28,8,4);
 const unsigned noseType=f16(0x2c,15,4),noseSize=f16(0x2c,11,4),noseY=f16(0x2c,7,5);
 const unsigned lipType=f16(0x2e,15,5),lipColor=f16(0x2e,10,2),lipSize=f16(0x2e,8,4),lipY=f16(0x2e,4,5);
 const unsigned glassesType=f16(0x30,15,4),glassesColor=f16(0x30,11,3),glassesSize=f16(0x30,7,3),glassesY=f16(0x30,4,5);
 const unsigned mustache=f16(0x32,15,2),beard=f16(0x32,13,2),beardColor=f16(0x32,11,3),mustacheSize=f16(0x32,8,4),mustacheY=f16(0x32,4,5);
 const unsigned mole=f16(0x34,15,1),moleSize=f16(0x34,14,4),moleY=f16(0x34,10,5),moleX=f16(0x34,5,5);
 // RFL's ranges (an out-of-range Mii is not one the Wii would show).
 if(faceShape>=8||skin>=6||feature>=12||hair>=72||hairColor>=8||browType>=24||browColor>=8||eyeType>=48||eyeColor>=6||
    noseType>=12||lipType>=24||lipColor>=3||glassesType>=9||glassesColor>=6||beardColor>=8||favorite>=12||w[0x16]>127||w[0x17]>127)return false;
 NativeMii n{};
 n[0]=3;n[3]=1u<<4; // version 3; origin console 1 (Wii)
 std::memcpy(&n[12],&w[0x18],4); // Mii ID
 std::memcpy(&n[4],&w[0x1c],4);  // the creator's system ID (first half)
 auto put=[&](unsigned offset,unsigned shift,unsigned count,unsigned value){
  for(unsigned b=0;b<count;++b){const unsigned bit=shift+b,byte=offset+bit/8,mask=1u<<(bit%8);
   if((value>>b)&1)n[byte]=std::uint8_t(n[byte]|mask);else n[byte]=std::uint8_t(n[byte]&~mask);}
 };
 put(24,0,1,female);put(24,1,4,month);put(24,5,5,day);put(24,10,4,favorite);
 for(unsigned i=0;i<10;++i){const unsigned c=be16(2+2*i);n[26+2*i]=std::uint8_t(c);n[27+2*i]=std::uint8_t(c>>8);if(name)(*name)[i]=std::uint16_t(c);}
 n[46]=w[0x16];n[47]=w[0x17];
 // Wii face feature -> 3DS makeup / wrinkles (as the 3DS's Wii import: mii2studio's table).
 constexpr std::uint8_t makeup[12]={0,1,6,9,0,0,0,0,0,7,0,0},wrinkles[12]={0,0,0,0,5,2,3,7,8,0,9,11};
 put(48,1,4,faceShape);put(48,5,3,skin);put(49,0,4,wrinkles[feature]);put(49,4,4,makeup[feature]);
 n[50]=std::uint8_t(hair);put(51,0,3,hairColor);put(51,3,1,hairPart);
 put(52,0,6,eyeType);put(52,6,3,eyeColor);put(52,9,4,eyeSize);put(52,13,3,3);put(52,16,5,eyeRotation);put(52,21,4,eyeX);put(52,25,5,eyeY);
 put(56,0,5,browType);put(56,5,3,browColor);put(56,8,4,browSize);put(56,12,3,3);put(56,16,4,browRotation);put(56,20,4,browX);put(56,24,5,browY);
 put(60,0,5,noseType);put(60,5,4,noseSize);put(60,9,5,noseY);
 put(62,0,6,lipType);put(62,6,3,lipColor);put(62,9,4,lipSize);put(62,13,3,3);
 put(64,0,5,lipY);put(64,5,3,mustache);
 put(66,0,3,beard);put(66,3,3,beardColor);put(66,6,4,mustacheSize);put(66,10,5,mustacheY);
 put(68,0,4,glassesType);put(68,4,3,glassesColor);put(68,7,4,glassesSize);put(68,11,5,glassesY);
 put(70,0,1,mole);put(70,1,4,moleSize);put(70,5,5,moleX);put(70,10,5,moleY);
 for(unsigned i=0;i<10;++i){const unsigned c=be16(0x36+2*i);n[72+2*i]=std::uint8_t(c);n[73+2*i]=std::uint8_t(c>>8);}
 out=n;return true;
}
// The ghost's Mii in its RKG (at least 0x88 bytes), or false.
inline bool ghostMii(const std::uint8_t* rkg,std::size_t size,NativeMii& out,std::array<std::uint16_t,10>* name=nullptr){
 return rkg&&size>=0x88&&wiiMiiToNative(rkg+0x3c,out,name);
}
// The body of a Mii racer of retail character 24-41 (the RKG's: its size,
// outfit and sex, as the race loads that character's model), clothed in the
// Mii's favourite colour: miiBodySpec with the size the character names.
inline bool miiBodyForCharacter(const MiiAppearance& appearance,unsigned character,MiiBodySpec& out){
 if(character<24||character>=42)return false;
 const unsigned id=character-24,size=id/6,outfit=id%6/2;
 MiiAppearance a=appearance;a.female=id%2!=0;
 constexpr unsigned half[3]={50,64,100}; // sums 100, 128, 200: small, medium, large
 a.height=a.weight=half[size];
 return miiBodySpec(a,outfit,out)&&out.retailCharacter==character;
}
// UTF-16 name -> UTF-8 (the race fonts' text).
inline void miiNameUtf8(const std::array<std::uint16_t,10>& name,char* out,std::size_t size){
 std::size_t at=0;
 for(auto c:name){if(!c)break;
  if(c<0x80){if(at+1>=size)break;out[at++]=char(c);}
  else if(c<0x800){if(at+2>=size)break;out[at++]=char(0xc0|(c>>6));out[at++]=char(0x80|(c&63));}
  else{if(at+3>=size)break;out[at++]=char(0xe0|(c>>12));out[at++]=char(0x80|((c>>6)&63));out[at++]=char(0x80|(c&63));}}
 if(size)out[at<size?at:size-1]=0;
}
}
