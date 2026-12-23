// SPDX-License-Identifier: GPL-2.0-or-later
// Mobi2Dev contributors, 2026-12-14. SDL dummy driver, no firmware required.
#include "common.hpp"
#include "handheld.hpp"
#include <cassert>

int main(int argc, char **argv) {
    SDL_setenv("MOBI2DEV_FRAME","1",1);
    if (SDL_Init(SDL_INIT_VIDEO)) return 1;
    auto window = SDL_CreateWindow("Test",0,0,640,480,SDL_WINDOW_HIDDEN);
    auto renderer = SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    assert(renderer);
    mobigo::Handheld frame;
    frame.init(window,renderer);
    std::string held;
    auto input = [&](std::string_view key,bool down) {
        assert(key=="lcd" || mobigo::matrix_key_from_name(key));
        held=down ? key : "";
    };
    int tx=-1, ty=-1;
    auto touch = [&](int x,int y){tx=x; ty=y;};
    auto click = [&](int x,int y,bool off=false,bool locked=false){
        SDL_Event ev{};
        ev.type=SDL_MOUSEBUTTONDOWN;
        ev.button.x=x;
        ev.button.y=y;
        return frame.pointer(window,renderer,ev,off,locked,input,touch);
    };
    click(512,300);
    assert(tx==160 && ty==120);
    click(885,112);
    assert(held=="exit");
    click(959,112);
    assert(held=="help");
    click(887,447);
    assert(held=="voldown");
    click(957,447);
    assert(held=="volup");
    click(102,103);
    assert(held=="off");
    assert(!click(102,103,false,true) && held.empty());
    assert(click(102,103,true));
    click(102,243);
    assert(held=="up");
    click(922,289);
    assert(held=="primary");
    click(512,570);
    click(131,635);
    assert(held=="q");
    SDL_Event up{};
    up.type=SDL_MOUSEBUTTONUP;
    frame.pointer(window,renderer,up,false,false,input,touch);
    SDL_Delay(100);
    frame.tick(input);
    assert(held.empty());
    click(511,635);
    assert(held=="z");
    assert(frame.keycode(SDLK_y)==SDLK_z);
    click(815,749);
    assert(frame.keycode(SDLK_y)==SDLK_y);
    click(511,635);
    assert(held=="y");
    click(911,635);
    assert(held=="del");
    click(891,692);
    assert(held=="enter");
    frame.release(input);
    assert(held.empty());
    if (argc==3) {
        auto src=SDL_LoadBMP(argv[1]);
        assert(src);
        auto tex=SDL_CreateTextureFromSurface(renderer,src);
        SDL_FreeSurface(src);
        SDL_SetWindowSize(window,1024,850);
        SDL_RenderSetLogicalSize(renderer,1024,850);
        frame.present(renderer,tex,false,false);
        int w,h;
        SDL_GetRendererOutputSize(renderer,&w,&h);
        if (w!=1024 || h!=850) return 3;
        auto out=SDL_CreateRGBSurfaceWithFormat(0,1024,850,32,SDL_PIXELFORMAT_ARGB8888);
        if (SDL_RenderReadPixels(renderer,nullptr,out->format->format,out->pixels,out->pitch) ||
            SDL_SaveBMP(out,argv[2])) return 2;
        SDL_FreeSurface(out);
        SDL_DestroyTexture(tex);
    }
    click(512,570);
    click(131,635);
    assert(held.empty());
    frame.present(renderer,nullptr,true,false);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::cout << "Handheld controls passed\n";
}
