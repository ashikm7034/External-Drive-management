#pragma once
#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib,"gdiplus.lib")

// Lightweight GDI+ helpers for the 3D isometric external SSD/HDD widget and glowing progress bar.
namespace glass {
using namespace Gdiplus;
ULONG_PTR token=0;
inline void init(){GdiplusStartupInput in;GdiplusStartup(&token,&in,nullptr);}
inline void shutdown(){if(token){GdiplusShutdown(token);token=0;}}
inline Color col(COLORREF c,BYTE a=255){return Color(a,GetRValue(c),GetGValue(c),GetBValue(c));}
inline void pathRect(GraphicsPath& p,float x,float y,float w,float h,float r){
 float d=std::min(r*2.f,std::min(w,h));
 if(d<=0.5f){p.AddRectangle(RectF(x,y,w,h));return;}
 p.AddArc(x,y,d,d,180,90);
 p.AddArc(x+w-d,y,d,d,270,90);
 p.AddArc(x+w-d,y+h-d,d,d,0,90);
 p.AddArc(x,y+h-d,d,d,90,90);
 p.CloseFigure();
}
inline void fillRound(HDC hdc,int x,int y,int w,int h,COLORREF fill,float r,BYTE alpha=255){
 if(w<=0||h<=0)return;
 Graphics g(hdc);g.SetSmoothingMode(SmoothingModeAntiAlias);
 GraphicsPath p;pathRect(p,float(x),float(y),float(w)-1.f,float(h)-1.f,r);
 SolidBrush b(col(fill,alpha));g.FillPath(&b,&p);
}
// Minimalist 3D isometric ribbed external SSD/HDD (inspired by Samsung T7 Shield).
inline void hddIsometric(HDC hdc,int cx,int cy,int width,bool active){
 Graphics g(hdc);g.SetSmoothingMode(SmoothingModeAntiAlias);
 float s=float(width)/240.f;
 float ox=float(cx),oy=float(cy);
 auto pt=[&](float x,float y){return PointF(ox+x*s,oy+y*s);};

 // Soft ambient ground shadow under drive
 PointF sh[4]={pt(-116,14),pt(-36,56),pt(118,-18),pt(36,-54)};
 GraphicsPath shPath;shPath.AddPolygon(sh,4);
 PathGradientBrush shBrush(&shPath);
 shBrush.SetCenterColor(Color(150,0,0,0));
 Color shOut(0,0,0,0);int cnt=1;shBrush.SetSurroundColors(&shOut,&cnt);
 g.FillPath(&shBrush,&shPath);

 // Right long side wall (dark slate extrusion)
 PointF rightWall[4]={pt(-32,44),pt(108,-24),pt(108,-42),pt(-32,26)};
 LinearGradientBrush rwBg(pt(-32,44),pt(108,-42),Color(255,34,42,52),Color(255,20,25,33));
 g.FillPolygon(&rwBg,rightWall,4);

 // Front bezel face (facing bottom-left, recessed port panel)
 PointF frontFace[4]={pt(-110,4),pt(-32,44),pt(-32,26),pt(-110,-14)};
 LinearGradientBrush ffBg(pt(-110,4),pt(-32,44),Color(255,44,53,66),Color(255,24,30,38));
 g.FillPolygon(&ffBg,frontFace,4);
 Pen ffRim(Color(180,92,108,128),1.1f*s);
 g.DrawPolygon(&ffRim,frontFace,4);

 // Recessed inner dark bezel
 PointF innerF[4]={pt(-103,1),pt(-39,34),pt(-39,24),pt(-103,-9)};
 SolidBrush innerBr(Color(255,14,17,22));
 g.FillPolygon(&innerBr,innerF,4);

 // Top metallic-slate body shell
 PointF topFace[4]={pt(-110,-14),pt(-32,26),pt(108,-42),pt(30,-78)};
 LinearGradientBrush topBg(pt(-80,-50),pt(80,-10),Color(255,82,94,110),Color(255,42,50,62));
 g.FillPolygon(&topBg,topFace,4);

 // Iconic ribbed top grooves (4 sleek raised ridges running along the drive)
 for(int i=0;i<4;i++){
  float t=0.14f+i*0.21f;
  float ax=-108+t*78,ay=-13+t*39;
  float bx=32+t*78,by=-77+t*35;
  float tw=10.f;
  PointF grv[4]={pt(ax,ay+1),pt(bx,by+1),pt(bx+tw*0.7f,by+tw*0.35f),pt(ax+tw*0.7f,ay+tw*0.35f)};
  SolidBrush grvBr(Color(125,18,22,28));
  g.FillPolygon(&grvBr,grv,4);
  PointF rdg[4]={pt(ax-1,ay-1),pt(bx-1,by-1),pt(bx+tw*0.38f,by+tw*0.18f),pt(ax+tw*0.38f,ay+tw*0.18f)};
  LinearGradientBrush rdgBg(pt(ax,ay),pt(bx,by),Color(255,112,126,144),Color(255,66,76,90));
  g.FillPolygon(&rdgBg,rdg,4);
 }

 // Crisp top edge highlight
 Pen topEdge(Color(145,165,182,202),1.0f*s);
 g.DrawLine(&topEdge,pt(-110,-14),pt(-32,26));
 g.DrawLine(&topEdge,pt(-32,26),pt(108,-42));

 // Front glowing amber LED + emerald activity LED
 auto drawLed=[&](float lx,float ly,Color core,Color glowCol){
  PointF p=pt(lx,ly);
  SolidBrush gl(Color(110,glowCol.GetR(),glowCol.GetG(),glowCol.GetB()));
  g.FillEllipse(&gl,p.X-5.f*s,p.Y-5.f*s,10.f*s,10.f*s);
  SolidBrush cr(core);
  g.FillEllipse(&cr,p.X-1.8f*s,p.Y-1.8f*s,3.6f*s,3.6f*s);
 };
 drawLed(-93,-1,Color(255,255,132,56),Color(255,255,100,40));
 drawLed(-82,4.5f,active?Color(255,74,222,128):Color(255,96,165,250),active?Color(255,34,197,94):Color(255,59,130,246));

 // USB-C port pill on front face
 PointF usbP=pt(-64,14);
 GraphicsState st=g.Save();
 g.TranslateTransform(usbP.X,usbP.Y);
 g.RotateTransform(26.5f);
 GraphicsPath port;pathRect(port,-8.f*s,-2.8f*s,16.f*s,5.6f*s,2.6f*s);
 SolidBrush portBg(Color(255,10,12,16));g.FillPath(&portBg,&port);
 Pen portRim(Color(220,90,104,122),0.9f*s);g.DrawPath(&portRim,&port);
 g.Restore(st);
}
// Sleek 3D glowing horizontal progress bar (blue -> cyan).
inline void glowBar(HDC hdc,int x,int y,int w,int h,double frac,bool warn){
 Graphics g(hdc);g.SetSmoothingMode(SmoothingModeAntiAlias);
 float r=float(h)*0.5f;
 GraphicsPath track;pathRect(track,float(x),float(y),float(w),float(h),r);
 SolidBrush trackBg(Color(255,54,60,72));g.FillPath(&trackBg,&track);
 float fw=float(std::max(0.0,std::min(1.0,frac))*w);
 if(fw>2.f){
  GraphicsPath gl;pathRect(gl,float(x),float(y)-2.f,fw,float(h)+4.f,r+2.f);
  SolidBrush glBr(warn?Color(52,249,115,92):Color(56,56,189,248));
  g.FillPath(&glBr,&gl);
  GraphicsPath fill;pathRect(fill,float(x),float(y),std::max(float(h),fw),float(h),r);
  LinearGradientBrush fb(PointF(float(x),float(y)),PointF(float(x)+std::max(float(h),fw),float(y)),
   warn?Color(255,244,63,94):Color(255,68,104,176),
   warn?Color(255,251,146,108):Color(255,103,232,249));
  g.FillPath(&fb,&fill);
 }
}
}
