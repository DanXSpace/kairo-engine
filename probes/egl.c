#include <stdio.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
int main(void){
 EGLDisplay d=eglGetPlatformDisplay(0x31dd,0,0);
 if(!eglInitialize(d,NULL,NULL))return 1;
 EGLint n, cfg[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_DEPTH_SIZE,24,EGL_NONE};
 EGLConfig c;
 if(!eglChooseConfig(d,cfg,&c,1,&n)||!n)return 2;
 EGLSurface s=eglCreatePbufferSurface(d,c,(int[]){EGL_WIDTH,32,EGL_HEIGHT,32,EGL_NONE});
 EGLContext x=eglCreateContext(d,c,0,(int[]){EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE});
 if(!eglMakeCurrent(d,s,s,x))return 3;
 printf("%s %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
 unsigned char p[4];
 glClearColor(1,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
 glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
 printf("%d %d %d\n",p[0],p[1],p[2]);
 return glGetError()||p[0]!=255||p[1]||p[2]!=255;
}
