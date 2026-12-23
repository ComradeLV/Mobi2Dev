// SPDX-License-Identifier: GPL-2.0-or-later
// Mobi2Dev contributors, 2026-12-14. Native SDL shell and pointer controls.
#pragma once

#include "ui_font.hpp"
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace mobigo {

class Handheld {
    using Color = unsigned;
    struct Key {
        SDL_Rect rect;
        std::string name, label;
        Color top, base;
    };
    static constexpr int width = 1024, closed = 600, opened = 850;
    static constexpr Color ink = 0x10385d, white = 0xffffff;
    static constexpr SDL_Rect lcd{192, 60, 640, 480};
    int preferredWidth = width;
    std::vector<Key> keys;
    bool expanded = false, swapYZ = true, touching = false;
    bool drawnOff = false, drawnLocked = false;
    SDL_Texture *shell = nullptr; // owned by the window renderer
    std::string held;
    Uint32 pressedAt = 0;
    bool released = false;
    int height() const { return expanded ? opened : closed; }

    static bool inside(SDL_Rect rect, int x, int y) {
        SDL_Point pt{x,y};
        return SDL_PointInRect(&pt, &rect);
    }
    void layout() {
        keys.clear();
        auto button = [&](int x, int y, int w, int h, std::string key, std::string label,
                          Color top = 0xffffff, Color base = 0xb9dbef) {
            keys.push_back({{x-w/2,y-h/2,w,h},key,label,top,base});
        };
        button(102,103,84,66,"off","",0xc6ff60,0x71ca24);
        button(102,243,48,48,"up","");
        button(102,335,48,48,"down","");
        button(56,289,48,48,"left","");
        button(148,289,48,48,"right","");
        button(885,112,62,60,"exit","",0xff9975,0xed3a39);
        button(959,112,62,60,"help","?",0xffec6a,0xffac13);
        button(922,289,108,108,"primary","",0xffec60,0xff9309);
        button(887,447,62,54,"voldown","-");
        button(957,447,62,54,"volup","+");
        button(922,531,72,40,"brightness","");
        button(512,570,184,37,"keyboard","QWERTY",0xb2eeff,0x66cbef);
        if (!expanded) return;
        auto row = [&](int x, int y, std::string_view letters) {
            for (char ch : letters) {
                char position = swapYZ && ch == 'y' ? 'z' : swapYZ && ch == 'z' ? 'y' : ch;
                button(x,y,66,46,std::string(1,position),std::string(1,ch));
                x += 76;
            }
        };
        row(131,635,"qwertyuiop");
        row(169,692,"asdfghjkl");
        row(245,749,"zxcvbnm");
        button(911,635,100,46,"del","DEL",0xffdf70,0xffac23);
        button(891,692,138,46,"enter","ENTER",0xc6ff60,0x71ca24);
        button(143,749,116,46,"caps","CAPS");
        button(815,749,134,46,"layout","Y/Z",0xb2eeff,0x66cbef);
        button(327,806,76,44,"leftarrow","<");
        button(512,806,272,44,"space","SPACE");
        button(697,806,76,44,"rightarrow",">");
    }

    // Render the molded shell once, at 2x, then sample it with linear filtering.
    // The guest LCD keeps its separate nearest-neighbour texture.
    struct Paint {
        SDL_Renderer *r;
        static SDL_Color rgb(Color c) {
            return {Uint8(c>>16),Uint8(c>>8),Uint8(c),255};
        }
        void color(Color c) {
            auto a = rgb(c);
            SDL_SetRenderDrawColor(r,a.r,a.g,a.b,255);
        }
        void box(int x,int y,int w,int h,int radius,Color top,Color bottom) {
            x*=2; y*=2; w*=2; h*=2; radius*=2;
            auto a=rgb(top), b=rgb(bottom);
            for (int i=0; i<h; ++i) {
                int d=std::max(0,radius-1-std::min(i,h-i-1));
                int inset=radius-int(std::sqrt(radius*radius-d*d)+.5);
                auto mix=[&](int from,int to){return Uint8(from+(to-from)*i/(h-1));};
                SDL_SetRenderDrawColor(r,mix(a.r,b.r),mix(a.g,b.g),mix(a.b,b.b),255);
                SDL_RenderDrawLine(r,x+inset,y+i,x+w-1-inset,y+i);
            }
        }
        void dot(int x,int y,int rad,Color c) {
            box(x-rad,y-rad,2*rad,2*rad,rad,c,c);
        }
        void line(int x,int y,int dx,int dy,int size,Color c) {
            int steps = std::max(std::abs(dx),std::abs(dy))*2;
            for (int i=0;i<=steps;++i) dot(x+dx*i/steps,y+dy*i/steps,size,c);
        }
        void text(int x,int y,std::string_view s,int scale,Color c) {
            desktop::ui_font::draw(r,2*x-desktop::ui_font::width(s,scale),
                2*y-7*scale,s,rgb(c),scale*2);
        }
        void arrow(int x,int y,int dx,int dy,int size,Color c) {
            for (int i=-1;i<=1;i+=2)
                line(x+dx*size/2,y+dy*size/2,(-dx+i*dy)*size,(-dy+i*dx)*size,3,c);
        }
        void key(const Key &key,bool off,bool locked,bool expanded,bool swap) {
            auto [l,t,w,h]=key.rect;
            auto &name=key.name;
            bool power=name=="off";
            int x=l+w/2, y=t+h/2;
            int radius=t>600 ? 13 : h/2;
            box(l-4,t-4,w+8,h+11,radius+4,0x07385a,0x5bc9ed);
            box(l-1,t+3,w+2,h+2,radius+1,0x19364b,0x16355f);
            Color top=power && locked ? 0xabbccc : key.top;
            Color base=power && locked ? 0x7897ad : key.base;
            box(l,t,w,h,radius,white,base);
            box(l+2,t+3,w-4,h-6,radius-3,top,base);
            if (power) {
                for (int a=36;a<=324;++a) {
                    double theta=a*3.14159265/180;
                    dot(x+int(std::round(15*std::sin(theta))),y+2-int(std::round(15*std::cos(theta))),3,ink);
                }
                line(x,y-17,0,16,3,ink);
                text(x,y+54,locked ? "USB" : off ? "ON" : "OFF",2,white);
            } else if (name=="primary") {
                dot(x,y,34,0xffbb29);
                dot(x,y,31,0xffd842);
                line(x-15,y,11,11,5,ink);
                line(x-4,y+11,21,-24,5,ink);
            } else if (name=="exit") {
                arrow(x-7,y-6,-1,0,9,white);
                line(x-9,y-6,20,0,3,white);
                line(x+11,y-6,0,16,3,white);
                line(x+11,y+10,-12,0,3,white);
            } else if (name=="brightness") {
                dot(x,y,7,ink);
                dot(x,y,4,0xe3f6ff);
                for (int i=0;i<8;i++) dot(x+int(std::round(12*std::cos(i*.785398))),
                                             y+int(std::round(12*std::sin(i*.785398))),2,ink);
            } else if (name=="keyboard") {
                text(x-12,y,"QWERTY",2,ink);
                arrow(x+57,y,0,expanded?-1:1,7,ink);
            } else if (name=="layout") {
                text(x,y,swap?"DE Y/Z":"US Y/Z",2,ink);
            } else if (name=="volup" || name=="voldown") {
                line(x-10,y,20,0,3,ink);
                if (name=="volup") line(x,y-10,0,20,3,ink);
            } else if (key.label.empty() || name=="leftarrow" || name=="rightarrow") {
                arrow(x,y,name.starts_with("left")?-1:name.starts_with("right")?1:0,
                      name=="up"?-1:name=="down"?1:0,9,ink);
            } else text(x,y,key.label,key.label.size()>1?2: name=="help"?4:3,ink);
        }
    };
    void drawShell(SDL_Renderer *renderer,bool off,bool locked) {
        if (shell) SDL_DestroyTexture(shell);
        shell = nullptr;
        auto surface=SDL_CreateRGBSurfaceWithFormat(0,2*width,2*height(),32,SDL_PIXELFORMAT_ARGB8888);
        if (!surface) throw std::runtime_error(SDL_GetError());
        auto r=SDL_CreateSoftwareRenderer(surface);
        if (!r) { SDL_FreeSurface(surface); throw std::runtime_error(SDL_GetError()); }
        Paint p{r};
        p.color(0x0b192c);
        SDL_RenderClear(r);
        if (expanded) {
            p.box(45,456,934,391,58,0x50c3ec,0x094983);
            p.box(55,493,914,344,50,0x103961,0x217eac);
        }
        p.box(5,7,1014,591,114,0x74d9ff,0x052a58);
        p.box(8,9,1008,579,109,0xc0f3ff,0x087fb6);
        p.box(10,14,1004,567,106,0x34c8fb,0x0764ac);
        for (int x : {18,836}) {
            p.box(x,40,170,508,85,0x198fc4,0x54bde7);
            p.box(x+3,44,164,497,82,0x46c9f3,0x0875b3);
        }
        p.box(152,14,720,567,48,0xbbefff,0x096897);
        p.box(156,18,712,557,46,0x80e6fc,0x25a3da);
        p.box(166,28,692,544,34,0x0a4772,0xa7ebff);
        p.box(169,31,686,536,31,0x34506b,0x0b233e);
        p.box(181,49,662,502,19,0x061625,0x315271);
        p.box(192,60,640,480,0,0x09131f,0x142232);
        p.dot(102,289,74,0x0766a0);
        p.dot(102,289,70,0x0a416f);
        p.dot(102,289,27,0x246392);
        p.dot(102,289,21,0x185380);
        p.dot(922,289,69,0x86dfff);
        p.dot(922,288,66,0x084f83);
        p.text(885,165,"EXIT",2,white);
        p.text(959,165,"HELP",2,white);
        p.text(922,397,"VOLUME",2,white);
        for (int i=-4;i<=4;++i) {
            int w=78-3*i*i;
            p.box(102-w/2,451+10*i,w,7,3,0x063e76,0x5bc8ed);
            p.box(102-w/2,451+10*i,w,5,2,0x092e57,0x16568a);
        }
        p.dot(443,41,5,off?0x0d293e:0x9dfa59);
        p.text(523,41,"MOBIGO 2",2,0xd7f0ff);
        for (auto &k: keys) p.key(k,off,locked,expanded,swapYZ);
        SDL_RenderPresent(r);
        shell=SDL_CreateTextureFromSurface(renderer,surface);
        SDL_DestroyRenderer(r);
        SDL_FreeSurface(surface);
        if (!shell) throw std::runtime_error(SDL_GetError());
        SDL_SetTextureScaleMode(shell,SDL_ScaleModeLinear);
        drawnOff=off;
        drawnLocked=locked;
    }
    void fit(SDL_Window *window,SDL_Renderer *renderer) {
        SDL_RenderSetLogicalSize(renderer,width,height());
        if (SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN) return;
        SDL_Rect area{0,0,width,opened+60};
        SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window),&area);
        int w,h,x,y;
        SDL_GetWindowSize(window,&w,&h);
        SDL_GetWindowPosition(window,&x,&y);
        double scale=std::min({double(preferredWidth)/width,
                               double(area.w)/width,double(area.h-56)/height()});
        int nw=int(width*scale), nh=int(height()*scale);
        SDL_SetWindowSize(window,nw,nh);
        SDL_SetWindowPosition(window,std::clamp(x+(w-nw)/2,area.x,area.x+area.w-nw),
                              std::clamp(y,area.y+36,area.y+area.h-nh));
    }
    void invalidate() {
        if (shell) SDL_DestroyTexture(shell);
        shell = nullptr;
    }
public:
    bool enabled = false;
    SDL_Keycode keycode(SDL_Keycode code) const {
        if (!enabled || !swapYZ) return code;
        return code==SDLK_y ? SDLK_z : code==SDLK_z ? SDLK_y : code;
    }
    void init(SDL_Window *window,SDL_Renderer *renderer) {
        const char *pref = std::getenv("MOBI2DEV_FRAME");
        if (pref && std::string_view(pref)=="0") return;
        enabled=true;
        SDL_SetWindowResizable(window,SDL_TRUE);
        SDL_SetWindowMinimumSize(window,width/2,closed/2);
        layout();
        fit(window,renderer);
    }
    void toggle(SDL_Window *window,SDL_Renderer *renderer) {
        if (!expanded && !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN))
            SDL_GetWindowSize(window,&preferredWidth,nullptr);
        expanded=!expanded;
        invalidate();
        layout();
        fit(window,renderer);
    }
    void present(SDL_Renderer *renderer,SDL_Texture *screen,bool off,bool locked) {
        if (!shell || off!=drawnOff || locked!=drawnLocked) drawShell(renderer,off,locked);
        SDL_SetRenderDrawColor(renderer,11,25,44,255);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer,shell,nullptr,nullptr);
        if (!off) SDL_RenderCopy(renderer,screen,nullptr,&lcd);
        if (!held.empty()) {
            for (const auto &k:keys) if (k.name==held) {
                auto [x,y,w,h]=k.rect;
                SDL_Rect src{x*2,y*2,w*2,h*2};
                SDL_Rect dst{x,y+2,w,h};
                SDL_SetTextureColorMod(shell,205,215,230);
                SDL_RenderCopy(renderer,shell,&src,&dst);
                SDL_SetTextureColorMod(shell,255,255,255);
            }
        }
        SDL_RenderPresent(renderer);
    }
    template<class Input> void release(Input &input) {
        if (!held.empty()) input(held,false);
        held.clear();
        released=false;
        if (touching) input("lcd",false);
        touching=false;
    }
    template<class Input> void tick(Input &input) {
        if (released && SDL_GetTicks()-pressedAt>=90) release(input);
    }
    // A drag belongs to the surface where it began. A short click must span
    // a guest keyboard scan, even if SDL delivered both events in one batch.
    template<class Input,class Touch>
    bool pointer(SDL_Window *window,SDL_Renderer *renderer,const SDL_Event &ev,
                 bool off,bool locked,Input &input,Touch &touch) {
        const bool drag=ev.type==SDL_MOUSEMOTION;
        const int x=drag ? ev.motion.x : ev.button.x, y=drag ? ev.motion.y : ev.button.y;
        if (ev.type==SDL_MOUSEBUTTONUP) {
            if (held.empty()) release(input);
            else { released=true; tick(input); }
            return false;
        }
        if (drag && !touching) return false;
        if (!drag) release(input);
        if (inside(lcd,x,y) && !off) {
            touching=true;
            touch((x-lcd.x)/2,(y-lcd.y)/2);
            return false;
        }
        if (drag) { release(input); return false; }
        for (auto &k:keys) {
            if (!inside(k.rect,x,y)) continue;
            if (k.name=="keyboard") { toggle(window,renderer); return false; }
            if (k.name=="layout") {
                swapYZ=!swapYZ;
                invalidate();
                layout();
                return false;
            }
            if (off) return k.name=="off" && !locked;
            if (locked && k.name=="off") return false;
            held=k.name;
            pressedAt=SDL_GetTicks();
            input(held,true);
            break;
        }
        return false;
    }
};

} // namespace mobigo
