/* ***** BEGIN LICENSE BLOCK *****
 *
 * The MIT License
 *
 * Copyright (c) 2026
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

#ifndef Y4MREADER_H_
#define Y4MREADER_H_

#include <QFile>
#include <QString>
#include <QVector>

#include "readerInterface.h"
#include "videoData.h"

class Y4MReader : public ReaderInterface {
public:
	Y4MReader();
	virtual VideoData* pullFrame(int wantedFrame);

	void setFileName(const QString& fn);
	void setInterlacedSource(bool x) { interlacedSourceOverride = x; }

private:
	void parseHeader(const QByteArray& header);
	void ensureFrameIndexed(int frameNumber);
	void ensureFullyIndexed();
	void readFrameData(VideoData* frame, int frameNumber);

	QString fileName;
	QFile file;
	QVector<qint64> frame_offsets;
	qint64 next_frame_header_pos;
	bool fully_indexed;
	bool interlacedSource;
	bool interlacedSourceOverride;
	int videoWidth;
	int videoHeight;
	GLvideo::PackingFmt packing_format;
	GLvideo::ChromaFmt chroma_format;
	unsigned frame_size;
	unsigned int bit_shift;
};

#endif
