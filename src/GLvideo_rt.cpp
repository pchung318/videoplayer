/* ***** BEGIN LICENSE BLOCK *****
 *
 * The MIT License
 *
 * Copyright (c) 2008 BBC Research
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * ***** END LICENSE BLOCK ***** */

#ifdef WITH_CONFIG_H
# include <config.h>
#endif

#include <QtCore>
#include <stdio.h>
#include <stdlib.h>

#include <GL/glew.h>

#ifdef Q_OS_WIN32
# include <GL/wglew.h>
#endif

#ifdef Q_OS_MACX
# include "osx.h"
#endif
#include "GLvideo_rtAdaptor.h"

#include "GLvideo_rt.h"
#include "GLvideo_osd.h"
#include "GLfrontend_old.h"

#include "videoData.h"
#include "videoTransport.h"
#include "readerInterface.h"
#include "stats.h"

#include "GLvideo_params.h"

#define DEBUG 0

static void dumpFramebufferOnce(int width, int height)
{
	static bool dumped = false;
	static int attempts = 0;
	const char *path = getenv("VIDEOPLAYER_DUMP_FRAMEBUFFER");
	if (dumped || !path || width <= 0 || height <= 0) {
		return;
	}
	if ((width < 1000 || height < 500) && getenv("VIDEOPLAYER_DUMP_FRAMEBUFFER_FULLSCREEN")) {
		return;
	}
	int skip = getenv("VIDEOPLAYER_DUMP_FRAMEBUFFER_SKIP")
		? atoi(getenv("VIDEOPLAYER_DUMP_FRAMEBUFFER_SKIP")) : 0;
	if (attempts++ < skip) {
		return;
	}
	dumped = true;

	unsigned char *pixels = (unsigned char *)malloc(width * height * 3);
	if (!pixels) {
		fprintf(stderr, "framebuffer dump: failed to allocate %d x %d RGB buffer\n", width, height);
		return;
	}

	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadBuffer(GL_BACK);
	glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels);

	FILE *fp = fopen(path, "wb");
	if (!fp) {
		perror("framebuffer dump fopen");
		free(pixels);
		return;
	}

	fprintf(fp, "P6\n%d %d\n255\n", width, height);
	for (int y = height - 1; y >= 0; --y) {
		fwrite(pixels + y * width * 3, 1, width * 3, fp);
	}
	fclose(fp);
	free(pixels);
	fprintf(stderr, "framebuffer dump: wrote %s (%dx%d)\n", path, width, height);
}


GLvideo_rt::GLvideo_rt(GLvideo_rtAdaptor *gl, VideoTransport *vt, GLvideo_params& params, GLfrontend_old* frontend)
	: QThread()
	, initialized(false)
	, doRendering(false)
	, viewport_width(1)
	, viewport_height(1)
	, fps_avg_period_actual(1)
	, fps_avg_period_effective(1)
	, fps_avg_period_effective_start(0)
	, fps_avg_period_actual_start(0)
	, fps_period_start(0)
	, gl(gl)
	, vt(vt)
	, frontend(frontend)
	, osd(NULL)
	, params(params)
{
#ifdef WITH_OSD
	osd = new GLvideo_osd(params);
#endif
}

GLvideo_rt::~GLvideo_rt()
{
	stopRendering();
	wait();
#ifdef WITH_OSD
	if(osd) delete osd;
#endif
}

void GLvideo_rt::stopRendering()
{
	doRendering = false;
}

void GLvideo_rt::resizeViewport(int width, int height)
{
	viewport_width = width;
	viewport_height = height;
	/* pass call on to the frontend (which manages the viewport) */
	if (frontend) {
		frontend->resizeViewport(width, height);
	}
}

void GLvideo_rt::run()
{
	if (DEBUG)
		printf("Starting renderthread\n");

	init();

	while (doRendering) {
		renderFrame();
	}
}

void GLvideo_rt::init()
{
	if (initialized) {
		return;
	}
	initialized = true;

	/* initialize the gl windowing adaptor */
	gl->init();

	frontend->resizeViewport(viewport_width, viewport_height);

	doRendering = true;

	GLenum err = glewInit();
	if (GLEW_OK != err)
		qWarning() << "failed to init glew\n";

	if(!GLEW_ARB_shader_objects)
		qWarning() << "opengl implementation does not support shader objects\n";

	if(!GLEW_ARB_pixel_buffer_object)
		qWarning() << "opengl implementation does not support pixel buffer objects\n";

	if(!GLEW_EXT_framebuffer_object)
		qWarning() << "opengl implementation does not support framebuffer objects\n";

#ifdef Q_OS_WIN32
	wglSwapIntervalEXT(1);
#endif
#ifdef Q_OS_MAC
	osxSwapInterval(1);
#endif

	/* startup: clear the buffers to stop rubbish being presented
	 * before first video frame is presented */
	glClearColor(0, 0, 0, 0);
	glDrawBuffer(GL_FRONT);
	glClear(GL_COLOR_BUFFER_BIT);
	glDrawBuffer(GL_BACK);
	glClear(GL_COLOR_BUFFER_BIT);

	fps_timer.start();
}

void GLvideo_rt::renderFrame()
{
	if (!doRendering) {
		return;
	}

	Stats::Section& stats = Stats::getSection("OpenGL");
	QTime perfTimer;

	perfTimer.start();
	/* request the next frame.  videoData might not change if using repeats
	 * or displaying fields */
	/* advance the video transport to the next frame.
	 * frames will be uploaded by GLactions called by the frontend */
	bool is_new_frame_period = vt->advance();
	VideoData* videoData = vt->getFrame(0);
	ReaderInterface* videoData_io = vt->getReader(0);

	perfTimer.restart();
	frontend->render();
	addStat(stats, "Frontend", perfTimer.elapsed(), "ms");
	dumpFramebufferOnce(viewport_width, viewport_height);

#ifdef WITH_OSD
	perfTimer.restart();

	glViewport(0, 0, viewport_width, viewport_height);
	glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		glOrtho(0, viewport_width, 0, viewport_height, -1, 1);
	glMatrixMode(GL_MODELVIEW);

	if (videoData_io && videoData) {
		const QString& tmp = videoData_io->getCaption(videoData->frame_number);
		params.caption = tmp;
	}
	if(osd && videoData) osd->render(viewport_width, viewport_height, videoData, params);

	addStat(stats, "OSD", perfTimer.elapsed(), "ms");
#endif

	perfTimer.restart();
	gl->swapBuffers();
	addStat(stats, "SwapBuffers", perfTimer.elapsed(), "ms");

	int fps_timer_time = fps_timer.elapsed();
	if (is_new_frame_period && !(fps_avg_period_effective++ % 10)) {
		addStat(stats, "VideoRate", 10e3/(fps_timer_time - fps_avg_period_effective_start), "Hz");
		fps_avg_period_effective_start = fps_timer_time;
	}
	if (!(fps_avg_period_actual++ % 10)) {
		addStat(stats, "VDURate", 10e3/(fps_timer_time - fps_avg_period_actual_start), "Hz");
		fps_avg_period_actual_start = fps_timer_time;
	}
	//measure overall frame period
	addStat(stats, "Interval", fps_timer_time - fps_period_start, "ms");
	fps_period_start = fps_timer_time;

	GLenum error;
	const GLubyte* errStr;
	if ((error = glGetError()) != GL_NO_ERROR) {
		errStr = gluErrorString(error);
		fprintf(stderr, "OpenGL Error: %s\n", errStr);
	}
}
