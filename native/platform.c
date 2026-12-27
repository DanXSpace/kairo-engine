#define _POSIX_C_SOURCE 200809L
#include <X11/Xutil.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Display *display;
static Window window;
static Colormap palette;
static Atom close_message;
static EGLDisplay egl;
static EGLSurface surface;
static EGLContext context;
static EGLConfig cfg;
static XImage *image;
static int copy_to_x11;
static int width, height, held[32], pressed[32], mx, my, dx, dy, scroll;
static const KeySym keys[] = {XK_Escape, XK_w, XK_s, XK_a, XK_d, XK_q, XK_e,
    XK_Left, XK_Right, XK_Up, XK_Down, XK_Shift_L, XK_space, XK_period,
    XK_minus, XK_equal, XK_r, XK_Tab, XK_o, XK_n, XK_Delete, XK_b, NoSymbol, NoSymbol, XK_v, XK_f, XK_k, XK_l,
    XK_1, XK_2, XK_3, XK_p};

double kairo_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

int32_t kairo_option(int32_t i) {
    static const char *names[] = {"KAIRO_DEMO","KAIRO_FRAMES","KAIRO_OFFSCREEN",
        "KAIRO_HEADLESS","KAIRO_CAPTURE","KAIRO_FIXED","KAIRO_WIDTH","KAIRO_HEIGHT","KAIRO_ENTITIES","KAIRO_PICK","KAIRO_NORMALS"};
    if ((unsigned)i >= sizeof names/sizeof *names) return -1;
    const char *s = getenv(names[i]);
    if (!s) return 0;
    if (i == 4) return *s != 0;
    char *end;
    long value = strtol(s,&end,10);
    if (end == s || *end || value < 0 || value > 10000000) {
        fprintf(stderr,"Invalid %s\n",names[i]); return -1;
    }
    return (int)value;
}

int32_t kairo_open(int32_t w, int32_t h, int32_t offscreen) {
    width = w; height = h;
    const char *copy = getenv("KAIRO_X11_READBACK");
    copy_to_x11 = !offscreen && copy && !strcmp(copy,"1");
    memset(held,0,sizeof held);
    memset(pressed,0,sizeof pressed);
    if (!offscreen) {
        display = XOpenDisplay(NULL);
        if (!display) { fprintf(stderr,"Cannot open X11 display. Use KAIRO_OFFSCREEN=1\n"); return 0; }
    }
    if (display && !copy_to_x11) {
        // The native handle is Xlib even when the desktop defaults to Wayland.
        egl = eglGetPlatformDisplay(EGL_PLATFORM_X11_EXT, display, NULL);
    } else {
        egl = eglGetPlatformDisplay(0x31DD /* EGL_PLATFORM_SURFACELESS_MESA */,NULL,NULL);
    }
    int pbuffer = offscreen || copy_to_x11;
    EGLint n, attrs[] = {EGL_SURFACE_TYPE, pbuffer ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,
        EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
    if (!eglInitialize(egl,NULL,NULL) || !eglChooseConfig(egl,attrs,&cfg,1,&n) || !n) goto error;
    if (pbuffer) {
        surface = eglCreatePbufferSurface(egl,cfg,(EGLint[]){EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE});
    }
    if (display) {
        EGLint id = (EGLint)XVisualIDFromVisual(DefaultVisual(display,DefaultScreen(display)));
        if (!copy_to_x11 && !eglGetConfigAttrib(egl,cfg,EGL_NATIVE_VISUAL_ID,&id)) goto error;
        XVisualInfo match = {.visualid = (VisualID)id};
        int count;
        XVisualInfo *v = XGetVisualInfo(display,VisualIDMask,&match,&count);
        if (!v) goto error;
        Window root = RootWindow(display,v->screen);
        palette = XCreateColormap(display,root,v->visual,AllocNone);
        XSetWindowAttributes a = {.colormap=palette, .border_pixel=0,
            .event_mask=StructureNotifyMask|KeyPressMask|KeyReleaseMask|PointerMotionMask|
                ButtonPressMask|ButtonReleaseMask|FocusChangeMask};
        window = XCreateWindow(display,root,0,0,w,h,0,v->depth,InputOutput,v->visual,
            CWColormap|CWBorderPixel|CWEventMask,&a);
        XFree(v);
        close_message = XInternAtom(display,"WM_DELETE_WINDOW",False);
        XSetWMProtocols(display,window,&close_message,1);
        XStoreName(display,window,"Kairo Engine");
        XMapWindow(display,window);
        if (!copy_to_x11) surface = eglCreateWindowSurface(egl,cfg,window,NULL);
    }
    context = eglCreateContext(egl,cfg,EGL_NO_CONTEXT,(EGLint[]){EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE});
    if (!surface || !context || !eglMakeCurrent(egl,surface,surface,context)) goto error;
    if (!pbuffer) eglSwapInterval(egl,1);
    return 1;
error:
    fprintf(stderr,"EGL initialization failed (0x%x)\n",eglGetError());
    return 0;
}

void kairo_close(void) {
    if (egl) {
        eglMakeCurrent(egl,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if (context) eglDestroyContext(egl,context);
        if (surface) eglDestroySurface(egl,surface);
        eglTerminate(egl);
    }
    if (image) { XDestroyImage(image); image=NULL; }
    if (window) XDestroyWindow(display,window);
    if (palette) XFreeColormap(display,palette);
    if (display) XCloseDisplay(display);
    display=NULL; window=palette=0; egl=NULL; context=NULL; surface=NULL;
}

static void button(int i, int down) {
    if (down && !held[i]) pressed[i]=1;
    held[i]=down;
}

int32_t kairo_poll(void) {
    int old_w=width, old_h=height;
    memset(pressed,0,sizeof pressed);
    dx=dy=scroll=0;
    while (display && XPending(display)) {
        XEvent e;
        XNextEvent(display,&e);
        switch (e.type) {
        case ClientMessage: if ((Atom)e.xclient.data.l[0]==close_message) return 0; break;
        case ConfigureNotify: width=e.xconfigure.width; height=e.xconfigure.height; break;
        case FocusOut: memset(held,0,sizeof held); break;
        case KeyPress: case KeyRelease:
            if (e.type==KeyRelease && XPending(display)) {
                XEvent next;
                XPeekEvent(display,&next);
                if (next.type==KeyPress && next.xkey.time==e.xkey.time && next.xkey.keycode==e.xkey.keycode) break;
            }
            for (unsigned i=0;i<sizeof keys/sizeof *keys;i++)
                if (keys[i] && XLookupKeysym(&e.xkey,0)==keys[i]) button(i,e.type==KeyPress);
            break;
        case ButtonPress: case ButtonRelease:
            mx=e.xbutton.x; my=e.xbutton.y;
            if (e.xbutton.button==1) button(22,e.type==ButtonPress);
            if (e.xbutton.button==3) button(23,e.type==ButtonPress);
            if (e.type==ButtonPress) scroll+=(e.xbutton.button==4)-(e.xbutton.button==5);
            break;
        case MotionNotify:
            if (held[23]) { dx+=e.xmotion.x-mx; dy+=e.xmotion.y-my; }
            mx=e.xmotion.x; my=e.xmotion.y; break;
        }
    }
    if (copy_to_x11 && (width!=old_w || height!=old_h)) {
        if (width>8192 || height>8192) return -1;
        EGLSurface next=eglCreatePbufferSurface(egl,cfg,(EGLint[]){EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE});
        if (!next || !eglMakeCurrent(egl,next,next,context)) {
            if (next) eglDestroySurface(egl,next);
            fprintf(stderr,"EGL resize failed (0x%x)\n",eglGetError());
            return -1;
        }
        eglDestroySurface(egl,surface);
        surface=next;
        if (image) { XDestroyImage(image); image=NULL; }
    }
    return !pressed[0] && !held[0];
}

int32_t kairo_key(int32_t k) {
    if ((unsigned)k < 32) return held[k];
    if ((unsigned)k < 64) return pressed[k-32];
    return 0;
}
double kairo_axis(int32_t k) {
    const int values[]={width,height,mx,my,dx,dy,scroll};
    return (unsigned)k<7 ? values[k] : 0;
}
// Optional bridge for a GPU that cannot present directly to the X server.
// The XImage owns the readback storage until the next resize or shutdown.
static int present_image(void) {
    int screen=DefaultScreen(display);
    if (!image) {
        image=XCreateImage(display,DefaultVisual(display,screen),DefaultDepth(display,screen),
            ZPixmap,0,NULL,width,height,32,0);
        if (!image || image->bits_per_pixel!=32 || image->bytes_per_line!=width*4 ||
            image->byte_order!=LSBFirst || image->red_mask!=0xff0000 || image->green_mask!=0xff00 ||
            image->blue_mask!=0xff) {
            fprintf(stderr,"X11 readback requires little-endian XRGB8888\n");
            return 0;
        }
        image->data=malloc((size_t)width*height*4);
        if (!image->data) return 0;
    }
    glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,image->data);
    if (glGetError()) return 0;
    // Flip rows and exchange red/blue bytes in place.
    uint32_t *pixels=(uint32_t*)image->data;
    for (int y=0;y<(height+1)/2;y++) {
        uint32_t *a=pixels+y*width, *b=pixels+(height-1-y)*width;
        for (int x=0;x<width;x++) {
            uint32_t top=a[x], bottom=b[x];
            a[x]=__builtin_bswap32(bottom)>>8;
            b[x]=__builtin_bswap32(top)>>8;
        }
    }
    XPutImage(display,window,DefaultGC(display,screen),image,0,0,0,0,width,height);
    XSync(display,False);
    return 1;
}

int32_t kairo_swap(void) {
    if (copy_to_x11) return present_image();
    if (!display) glFinish();
    return eglSwapBuffers(egl,surface);
}

void kairo_stats(int32_t frames, double elapsed, double update, double simulation, int32_t draws, int32_t triangles, int32_t active) {
    char line[256];
    snprintf(line,sizeof line,"Kairo | %d frames | %.2f fps | %.3f ms | update %.4f ms | sim %.3f s | %d draws | %d triangles | %d active",
        frames,frames/elapsed,elapsed*1000/frames,update*1000/frames,simulation,draws,triangles,active);
    puts(line);
    if (display) XStoreName(display,window,line);
}
