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

#include <QtCore>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "stats.h"
#include "y4mReader.h"

using namespace GLvideo;

Y4MReader::Y4MReader()
	: next_frame_header_pos(0)
	, fully_indexed(false)
	, interlacedSource(false)
	, interlacedSourceOverride(false)
	, videoWidth(0)
	, videoHeight(0)
	, packing_format(V8P)
	, chroma_format(Cr420)
	, frame_size(0)
	, bit_shift(0)
{
	randomAccess = true;
}

static int parsePositiveInt(const QByteArray& token)
{
	bool ok = false;
	int value = token.toInt(&ok);
	if (!ok || value <= 0) {
		fprintf(stderr, "Invalid y4m integer token '%s'\n", token.constData());
		exit(1);
	}
	return value;
}

static void parseRatio(const QByteArray& token, int& numerator, int& denominator,
                       bool allowUnspecified)
{
	QList<QByteArray> parts = token.split(':');
	if (parts.size() != 2) {
		fprintf(stderr, "Invalid y4m ratio token '%s'\n", token.constData());
		exit(1);
	}
	if (allowUnspecified && parts[0] == "0" && parts[1] == "0") {
		numerator = 1;
		denominator = 1;
		return;
	}
	numerator = parsePositiveInt(parts[0]);
	denominator = parsePositiveInt(parts[1]);
}

void Y4MReader::parseHeader(const QByteArray& header)
{
	QByteArray trimmed = header.trimmed();
	if (!trimmed.startsWith("YUV4MPEG2")) {
		fprintf(stderr, "'%s' is not a YUV4MPEG2 stream\n", fileName.toLatin1().data());
		exit(1);
	}

	QByteArray chroma("420jpeg");
	int fps_num = 1;
	int fps_den = 1;

	QList<QByteArray> tokens = trimmed.split(' ');
	for (int i = 1; i < tokens.size(); ++i) {
		const QByteArray& token = tokens[i];
		if (token.isEmpty()) {
			continue;
		}
		switch (token[0]) {
		case 'W':
			videoWidth = parsePositiveInt(token.mid(1));
			break;
		case 'H':
			videoHeight = parsePositiveInt(token.mid(1));
			break;
		case 'F':
			parseRatio(token.mid(1), fps_num, fps_den, false);
			break;
		case 'A':
			parseRatio(token.mid(1), sample_aspect_ratio_numerator,
			           sample_aspect_ratio_denominator, true);
			break;
		case 'I':
			interlacedSource = token.size() > 1 && token[1] != 'p';
			break;
		case 'C':
			chroma = token.mid(1);
			break;
		default:
			break;
		}
	}

	if (videoWidth <= 0 || videoHeight <= 0) {
		fprintf(stderr, "Y4M stream must specify width and height\n");
		exit(1);
	}

	if (chroma == "420" || chroma == "420jpeg" || chroma == "420mpeg2" ||
	    chroma == "420paldv") {
		packing_format = V8P;
		chroma_format = Cr420;
		bit_shift = 0;
	}
	else if (chroma == "420p10") {
		packing_format = V16P;
		chroma_format = Cr420;
		bit_shift = 6;
	}
	else {
		fprintf(stderr, "Unsupported y4m chroma format C%s; only 8-bit and 10-bit 4:2:0 are supported\n",
		        chroma.constData());
		exit(1);
	}

	fps = (double)fps_num / (double)fps_den;
	frame_size = sizeofFrame(packing_format, chroma_format, videoWidth, videoHeight);
}

void Y4MReader::ensureFrameIndexed(int frameNumber)
{
	while (frame_offsets.size() <= frameNumber && !fully_indexed) {
		if (!file.seek(next_frame_header_pos)) {
			fprintf(stderr, "Failed to seek y4m frame header in '%s'\n",
			        fileName.toLatin1().data());
			exit(1);
		}
		QByteArray frame_header = file.readLine();
		if (frame_header.isEmpty()) {
			fully_indexed = true;
			return;
		}
		if (!frame_header.startsWith("FRAME")) {
			fprintf(stderr, "Expected y4m FRAME marker at byte %lld in '%s'\n",
			        (long long)(file.pos() - frame_header.size()),
			        fileName.toLatin1().data());
			exit(1);
		}

		qint64 data_offset = file.pos();
		if (data_offset + frame_size > file.size()) {
			fprintf(stderr, "Truncated y4m frame at byte %lld in '%s'\n",
			        (long long)data_offset,
			        fileName.toLatin1().data());
			exit(1);
		}
		frame_offsets.push_back(data_offset);
		next_frame_header_pos = data_offset + frame_size;
	}
}

void Y4MReader::ensureFullyIndexed()
{
	while (!fully_indexed) {
		ensureFrameIndexed(frame_offsets.size());
	}
	if (frame_offsets.empty()) {
		fprintf(stderr, "Y4M stream contains no frames: '%s'\n",
		        fileName.toLatin1().data());
		exit(1);
	}
}

void Y4MReader::setFileName(const QString& fn)
{
	fileName = fn;
	file.setFileName(fileName);
	if (!file.open(QIODevice::ReadOnly)) {
		fprintf(stderr, "Failed to open '%s': %s\n",
		        fileName.toLatin1().data(),
		        file.errorString().toLatin1().data());
		exit(1);
	}

	QByteArray header = file.readLine();
	parseHeader(header);
	next_frame_header_pos = file.pos();
	ensureFrameIndexed(0);
}

void Y4MReader::readFrameData(VideoData* frame, int frameNumber)
{
	void* const data = frame->data.plane[0].data->ptr;
	qint64 offset = frame_offsets[frameNumber];
	if (!file.seek(offset)) {
		fprintf(stderr, "Failed to seek y4m frame %d in '%s'\n",
		        frameNumber, fileName.toLatin1().data());
		exit(1);
	}

	qint64 done = 0;
	while (done < frame_size) {
		qint64 len = file.read((char*)data + done, frame_size - done);
		if (len <= 0) {
			fprintf(stderr, "Failed to read y4m frame %d at byte %lld in '%s'\n",
			        frameNumber, (long long)(offset + done),
			        fileName.toLatin1().data());
			exit(1);
		}
		done += len;
	}
}

VideoData* Y4MReader::pullFrame(int frameNumber)
{
	static int debug_frames = 0;
	bool debug = getenv("VIDEOPLAYER_DEBUG_Y4M") && debug_frames++ < 40;
	if (debug) {
		fprintf(stderr, "y4m pullFrame request=%d indexed=%d fully=%d next_header=%lld\n",
		        frameNumber, frame_offsets.size(), fully_indexed,
		        (long long)next_frame_header_pos);
	}
	if (frameNumber < 0) {
		ensureFullyIndexed();
		int lastFrameNum = frame_offsets.size() - 1;
		frameNumber *= -1;
		frameNumber %= (lastFrameNum + 1);
		frameNumber = lastFrameNum - frameNumber;
	}
	ensureFrameIndexed(frameNumber);
	if (frameNumber >= frame_offsets.size()) {
		ensureFullyIndexed();
		frameNumber %= frame_offsets.size();
	}
	ensureFrameIndexed(frameNumber + 1);
	int lastFrameNum = fully_indexed ? frame_offsets.size() - 1 : -1;

	VideoData* frame = new VideoData();
	frame->data.packing_format = packing_format;
	frame->data.chroma_format = chroma_format;
	setPlaneDimensions(*(PictureData<void>*) &frame->data, packing_format, chroma_format,
	                   videoWidth, videoHeight);

	frame->data.plane[0].data = std::shared_ptr<DataPtr>(
		new DataPtr_valloc(frame_size));
	uint8_t* ptr = (uint8_t*) frame->data.plane[0].data->ptr;
	for (unsigned i = 1; i < frame->data.plane.size(); i++) {
		ptr += frame->data.plane[i - 1].length;
		frame->data.plane[i].data = std::shared_ptr<DataPtr>(new DataPtr_alias(ptr));
	}

	frame->frame_number = frameNumber;
	frame->is_first_frame = frameNumber == 0;
	frame->is_last_frame = fully_indexed && frameNumber == lastFrameNum;
	frame->is_interlaced = interlacedSourceOverride || interlacedSource;
	frame->sample_aspect_ratio_numerator = sample_aspect_ratio_numerator;
	frame->sample_aspect_ratio_denominator = sample_aspect_ratio_denominator;
	frame->data.sar = (float) sample_aspect_ratio_numerator
		/ (float) sample_aspect_ratio_denominator;

	QTime timer;
	timer.restart();
	readFrameData(frame, frameNumber);
	if (bit_shift > 0) {
		shiftPlanar16PixelData(frame->data, bit_shift);
	}
	if (debug) {
		fprintf(stderr, "y4m frame ready=%d indexed=%d fully=%d read_ms=%d\n",
		        frameNumber, frame_offsets.size(), fully_indexed, timer.elapsed());
	}

	Stats::Section& stats = Stats::getSection("Y4M Reader");
	addStat(stats, "Read", timer.elapsed(), "ms");
	addStat(stats, "VideoWidth", videoWidth);
	addStat(stats, "VideoHeight", videoHeight);
	addStat(stats, "FirstFrame", 0);
	addStat(stats, "LastFrame", lastFrameNum);
	addStat(stats, "VideoFormat", "y4m");

	return frame;
}
