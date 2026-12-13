#include "ImageCodec/ImageCodec.hpp"

#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <jpeglib.h>
#include <png.h>
#include <webp/decode.h>

static const uint8_t PNG_SIGNATURE[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

ImageCodec::Format ImageCodec::Detect(const uint8_t* bytes, size_t length)
{
    if (!bytes) return Format::Unknown;

    if (length >= 8 && std::memcmp(bytes, PNG_SIGNATURE, 8) == 0) return Format::Png;
    if (length >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF) return Format::Jpeg;

    if (length >= 12 && std::memcmp(bytes, "RIFF", 4) == 0 && std::memcmp(bytes + 8, "WEBP", 4) == 0) return Format::Webp;
    if (length >= 6 && (std::memcmp(bytes, "GIF87a", 6) == 0 || std::memcmp(bytes, "GIF89a", 6) == 0)) return Format::Gif;

    return Format::Unknown;
}

const char* ImageCodec::FormatName(Format format)
{
    switch (format)
    {
        case Format::Png: return "png";
        case Format::Jpeg: return "jpeg";
        case Format::Webp: return "webp";
        case Format::Gif: return "gif";
        default: return "unknown";
    }
}

const char* ImageCodec::ResultName(Result result)
{
    switch (result)
    {
        case Result::Ok: return "Ok";
        case Result::UnknownFormat: return "UnknownFormat";
        case Result::Corrupt: return "Corrupt";
        case Result::TooLarge: return "TooLarge";
        default: return "AllocationFailed";
    }
}

void ImageCodec::Release(Image& image)
{
    std::free(image.pixels);

    image.pixels = nullptr;
    image.width = 0;
    image.height = 0;
    image.stride = 0;
    image.hasAlpha = false;
}

static bool AllocateImage(ImageCodec::Image& image, uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0) return false;
    if (width > ImageCodec::MAX_DIMENSION || height > ImageCodec::MAX_DIMENSION) return false;

    size_t stride = static_cast<size_t>(width) * 4;
    size_t total = stride * height;

    image.pixels = static_cast<uint8_t*>(std::calloc(total, 1));
    if (!image.pixels) return false;

    image.width = width;
    image.height = height;
    image.stride = static_cast<uint32_t>(stride);

    return true;
}

struct PngSource
{
    const uint8_t* bytes;
    size_t length;
    size_t offset;
};

static void ReadPngBytes(png_structp png, png_bytep into, png_size_t wanted)
{
    PngSource* source = static_cast<PngSource*>(png_get_io_ptr(png));

    if (!source || source->offset + wanted > source->length)
    {
        png_error(png, "read past the end of the image");
        return;
    }

    std::memcpy(into, source->bytes + source->offset, wanted);
    source->offset += wanted;
}

static void SwallowPngWarning(png_structp, png_const_charp)
{
}

static void EscapePngError(png_structp png, png_const_charp)
{
    longjmp(png_jmpbuf(png), 1);
}

static ImageCodec::Result DecodePng(const uint8_t* bytes, size_t length, ImageCodec::Image& image, bool measureOnly,
                                    uint32_t& measuredWidth, uint32_t& measuredHeight)
{
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, &EscapePngError, &SwallowPngWarning);
    if (!png) return ImageCodec::Result::AllocationFailed;

    png_infop info = png_create_info_struct(png);
    if (!info)
    {
        png_destroy_read_struct(&png, nullptr, nullptr);
        return ImageCodec::Result::AllocationFailed;
    }

    std::vector<png_bytep> rows;

    if (setjmp(png_jmpbuf(png)))
    {
        png_destroy_read_struct(&png, &info, nullptr);
        if (!measureOnly) ImageCodec::Release(image);

        return ImageCodec::Result::Corrupt;
    }

    PngSource source{bytes, length, 0};
    png_set_read_fn(png, &source, &ReadPngBytes);
    png_read_info(png, info);

    png_uint_32 width = 0;
    png_uint_32 height = 0;
    int depth = 0;
    int colorType = 0;

    png_get_IHDR(png, info, &width, &height, &depth, &colorType, nullptr, nullptr, nullptr);

    if (measureOnly)
    {
        measuredWidth = width;
        measuredHeight = height;
        png_destroy_read_struct(&png, &info, nullptr);

        return ImageCodec::Result::Ok;
    }

    bool hasAlpha = colorType == PNG_COLOR_TYPE_RGB_ALPHA || colorType == PNG_COLOR_TYPE_GRAY_ALPHA
                    || png_get_valid(png, info, PNG_INFO_tRNS) != 0;

    if (depth == 16) png_set_strip_16(png);
    if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);

    png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    png_set_bgr(png);
    png_read_update_info(png, info);

    if (!AllocateImage(image, width, height))
    {
        png_destroy_read_struct(&png, &info, nullptr);
        return width > ImageCodec::MAX_DIMENSION || height > ImageCodec::MAX_DIMENSION ? ImageCodec::Result::TooLarge
                                                                                       : ImageCodec::Result::AllocationFailed;
    }

    rows.resize(height);
    for (png_uint_32 row = 0; row < height; ++row) rows[row] = image.pixels + static_cast<size_t>(row) * image.stride;

    png_read_image(png, rows.data());
    png_read_end(png, nullptr);
    png_destroy_read_struct(&png, &info, nullptr);

    image.hasAlpha = hasAlpha;
    return ImageCodec::Result::Ok;
}

struct JpegErrorSink
{
    jpeg_error_mgr manager;
    jmp_buf escape;
};

static void EscapeJpegError(j_common_ptr info)
{
    JpegErrorSink* sink = reinterpret_cast<JpegErrorSink*>(info->err);
    longjmp(sink->escape, 1);
}

static void SwallowJpegMessage(j_common_ptr)
{
}

static ImageCodec::Result DecodeJpeg(const uint8_t* bytes, size_t length, ImageCodec::Image& image, bool measureOnly,
                                     uint32_t& measuredWidth, uint32_t& measuredHeight)
{
    jpeg_decompress_struct decoder;
    JpegErrorSink sink;

    decoder.err = jpeg_std_error(&sink.manager);
    sink.manager.error_exit = &EscapeJpegError;
    sink.manager.output_message = &SwallowJpegMessage;

    if (setjmp(sink.escape))
    {
        jpeg_destroy_decompress(&decoder);
        if (!measureOnly) ImageCodec::Release(image);

        return ImageCodec::Result::Corrupt;
    }

    jpeg_create_decompress(&decoder);
    jpeg_mem_src(&decoder, bytes, static_cast<unsigned long>(length));

    if (jpeg_read_header(&decoder, TRUE) != JPEG_HEADER_OK)
    {
        jpeg_destroy_decompress(&decoder);
        return ImageCodec::Result::Corrupt;
    }

    if (measureOnly)
    {
        measuredWidth = decoder.image_width;
        measuredHeight = decoder.image_height;
        jpeg_destroy_decompress(&decoder);

        return ImageCodec::Result::Ok;
    }

    decoder.out_color_space = JCS_EXT_BGRA;
    jpeg_start_decompress(&decoder);

    if (!AllocateImage(image, decoder.output_width, decoder.output_height))
    {
        bool tooLarge = decoder.output_width > ImageCodec::MAX_DIMENSION || decoder.output_height > ImageCodec::MAX_DIMENSION;
        jpeg_destroy_decompress(&decoder);

        return tooLarge ? ImageCodec::Result::TooLarge : ImageCodec::Result::AllocationFailed;
    }

    while (decoder.output_scanline < decoder.output_height)
    {
        uint8_t* row = image.pixels + static_cast<size_t>(decoder.output_scanline) * image.stride;
        jpeg_read_scanlines(&decoder, &row, 1);
    }

    jpeg_finish_decompress(&decoder);
    jpeg_destroy_decompress(&decoder);

    image.hasAlpha = false;
    return ImageCodec::Result::Ok;
}

static ImageCodec::Result DecodeWebp(const uint8_t* bytes, size_t length, ImageCodec::Image& image, bool measureOnly,
                                     uint32_t& measuredWidth, uint32_t& measuredHeight)
{
    int width = 0;
    int height = 0;

    if (!WebPGetInfo(bytes, length, &width, &height)) return ImageCodec::Result::Corrupt;

    if (measureOnly)
    {
        measuredWidth = static_cast<uint32_t>(width);
        measuredHeight = static_cast<uint32_t>(height);

        return ImageCodec::Result::Ok;
    }

    if (!AllocateImage(image, static_cast<uint32_t>(width), static_cast<uint32_t>(height)))
    {
        bool tooLarge = static_cast<uint32_t>(width) > ImageCodec::MAX_DIMENSION
                        || static_cast<uint32_t>(height) > ImageCodec::MAX_DIMENSION;

        return tooLarge ? ImageCodec::Result::TooLarge : ImageCodec::Result::AllocationFailed;
    }

    uint8_t* decoded = WebPDecodeBGRAInto(bytes, length, image.pixels, static_cast<size_t>(image.stride) * image.height,
                                          static_cast<int>(image.stride));

    if (!decoded)
    {
        ImageCodec::Release(image);
        return ImageCodec::Result::Corrupt;
    }

    image.hasAlpha = true;
    return ImageCodec::Result::Ok;
}

struct GifReader
{
    const uint8_t* bytes;
    size_t length;
    size_t offset;

    bool Has(size_t count) const
    {
        return offset <= length && length - offset >= count;
    }

    uint8_t Byte()
    {
        return bytes[offset++];
    }

    uint16_t Word()
    {
        uint16_t value = static_cast<uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
        offset += 2;
        return value;
    }

    bool SkipSubBlocks()
    {
        while (Has(1))
        {
            uint8_t size = Byte();
            if (size == 0)
            {
                return true;
            }
            if (!Has(size))
            {
                return false;
            }
            offset += size;
        }
        return false;
    }

    bool ReadColorTable(uint8_t flags, const uint8_t*& table, uint32_t& colors)
    {
        colors = 2u << (flags & 7);
        if (!Has(colors * 3))
        {
            return false;
        }
        table = bytes + offset;
        offset += colors * 3;
        return true;
    }
};

static bool DecodeGifIndices(GifReader& reader, uint32_t pixelCount, std::vector<uint8_t>& indices)
{
    static constexpr uint32_t MAX_CODES = 4096;

    if (!reader.Has(1))
    {
        return false;
    }

    uint32_t minimumCodeSize = reader.Byte();
    if (minimumCodeSize < 2 || minimumCodeSize > 11)
    {
        return false;
    }

    uint32_t clearCode = 1u << minimumCodeSize;
    uint32_t endCode = clearCode + 1;

    std::vector<uint16_t> prefix(MAX_CODES);
    std::vector<uint8_t> suffix(MAX_CODES);
    std::vector<uint8_t> stack(MAX_CODES + 1);
    for (uint32_t code = 0; code < clearCode; ++code)
    {
        suffix[code] = static_cast<uint8_t>(code);
    }

    uint32_t codeSize = minimumCodeSize + 1;
    uint32_t nextCode = endCode + 1;
    int32_t previous = -1;
    uint8_t first = 0;

    uint32_t bits = 0;
    uint32_t bitCount = 0;
    uint8_t blockLeft = 0;
    bool ended = false;

    indices.clear();
    indices.reserve(pixelCount);

    while (!ended && indices.size() < pixelCount)
    {
        while (bitCount < codeSize && !ended)
        {
            if (blockLeft == 0)
            {
                if (!reader.Has(1))
                {
                    return !indices.empty();
                }
                blockLeft = reader.Byte();
                ended = blockLeft == 0;
            }
            else
            {
                if (!reader.Has(1))
                {
                    return !indices.empty();
                }
                bits |= static_cast<uint32_t>(reader.Byte()) << bitCount;
                bitCount += 8;
                --blockLeft;
            }
        }
        if (ended)
        {
            break;
        }

        uint32_t code = bits & ((1u << codeSize) - 1);
        bits >>= codeSize;
        bitCount -= codeSize;

        if (code == clearCode)
        {
            codeSize = minimumCodeSize + 1;
            nextCode = endCode + 1;
            previous = -1;
            continue;
        }
        if (code == endCode)
        {
            break;
        }

        if (previous < 0)
        {
            if (code >= clearCode)
            {
                return false;
            }
            first = static_cast<uint8_t>(code);
            indices.push_back(first);
            previous = static_cast<int32_t>(code);
            continue;
        }

        uint32_t current = code;
        size_t depth = 0;

        if (code >= nextCode)
        {
            if (code != nextCode)
            {
                return false;
            }
            stack[depth++] = first;
            current = static_cast<uint32_t>(previous);
        }

        while (current >= clearCode)
        {
            if (current >= nextCode || depth >= MAX_CODES)
            {
                return false;
            }
            stack[depth++] = suffix[current];
            current = prefix[current];
        }
        first = static_cast<uint8_t>(current);
        stack[depth++] = first;

        while (depth > 0 && indices.size() < pixelCount)
        {
            indices.push_back(stack[--depth]);
        }

        if (nextCode < MAX_CODES)
        {
            prefix[nextCode] = static_cast<uint16_t>(previous);
            suffix[nextCode] = first;
            ++nextCode;
            if (nextCode == (1u << codeSize) && codeSize < 12)
            {
                ++codeSize;
            }
        }
        previous = static_cast<int32_t>(code);
    }

    if (!ended)
    {
        if (!reader.Has(blockLeft))
        {
            return !indices.empty();
        }
        reader.offset += blockLeft;
        reader.SkipSubBlocks();
    }

    return true;
}

static ImageCodec::Result DecodeGif(const uint8_t* bytes, size_t length, ImageCodec::Image& image, bool measureOnly,
                                    uint32_t& measuredWidth, uint32_t& measuredHeight)
{
    GifReader reader{bytes, length, 6};
    if (!reader.Has(7))
    {
        return ImageCodec::Result::Corrupt;
    }

    uint32_t width = reader.Word();
    uint32_t height = reader.Word();
    uint8_t screenFlags = reader.Byte();
    reader.offset += 2;

    if (width == 0 || height == 0)
    {
        return ImageCodec::Result::Corrupt;
    }

    if (measureOnly)
    {
        measuredWidth = width;
        measuredHeight = height;
        return ImageCodec::Result::Ok;
    }

    const uint8_t* globalTable = nullptr;
    uint32_t globalColors = 0;
    if ((screenFlags & 0x80) && !reader.ReadColorTable(screenFlags, globalTable, globalColors))
    {
        return ImageCodec::Result::Corrupt;
    }

    int32_t transparentIndex = -1;

    while (reader.Has(1))
    {
        uint8_t introducer = reader.Byte();

        if (introducer == 0x3B)
        {
            break;
        }

        if (introducer == 0x21)
        {
            if (!reader.Has(1))
            {
                return ImageCodec::Result::Corrupt;
            }

            uint8_t label = reader.Byte();
            if (label == 0xF9 && reader.Has(6) && bytes[reader.offset] == 4 && (bytes[reader.offset + 1] & 1))
            {
                transparentIndex = bytes[reader.offset + 4];
            }

            if (!reader.SkipSubBlocks())
            {
                return ImageCodec::Result::Corrupt;
            }
            continue;
        }

        if (introducer != 0x2C || !reader.Has(9))
        {
            return ImageCodec::Result::Corrupt;
        }

        uint32_t left = reader.Word();
        uint32_t top = reader.Word();
        uint32_t frameWidth = reader.Word();
        uint32_t frameHeight = reader.Word();
        uint8_t frameFlags = reader.Byte();

        const uint8_t* table = globalTable;
        uint32_t colors = globalColors;
        if ((frameFlags & 0x80) && !reader.ReadColorTable(frameFlags, table, colors))
        {
            return ImageCodec::Result::Corrupt;
        }
        if (!table)
        {
            return ImageCodec::Result::Corrupt;
        }

        std::vector<uint8_t> indices;
        if (!DecodeGifIndices(reader, frameWidth * frameHeight, indices))
        {
            return ImageCodec::Result::Corrupt;
        }

        if (!AllocateImage(image, width, height))
        {
            if (width > ImageCodec::MAX_DIMENSION || height > ImageCodec::MAX_DIMENSION)
            {
                return ImageCodec::Result::TooLarge;
            }
            return ImageCodec::Result::AllocationFailed;
        }

        static const uint32_t PASS_START[4] = {0, 4, 2, 1};
        static const uint32_t PASS_STEP[4] = {8, 8, 4, 2};
        bool interlaced = (frameFlags & 0x40) != 0;
        uint32_t pass = 0;
        uint32_t row = 0;
        bool transparent = left != 0 || top != 0 || frameWidth < width || frameHeight < height;

        for (uint32_t line = 0; line < frameHeight; ++line)
        {
            uint32_t y = line;
            if (interlaced)
            {
                while (pass < 4 && row >= frameHeight)
                {
                    ++pass;
                    if (pass < 4)
                    {
                        row = PASS_START[pass];
                    }
                }
                if (pass >= 4)
                {
                    break;
                }
                y = row;
                row += PASS_STEP[pass];
            }

            uint32_t canvasY = top + y;
            if (canvasY >= height)
            {
                continue;
            }
            uint32_t* out = reinterpret_cast<uint32_t*>(image.pixels + static_cast<size_t>(canvasY) * image.stride);

            for (uint32_t x = 0; x < frameWidth; ++x)
            {
                size_t at = static_cast<size_t>(line) * frameWidth + x;
                uint32_t canvasX = left + x;
                if (canvasX >= width)
                {
                    continue;
                }

                if (at >= indices.size() || static_cast<int32_t>(indices[at]) == transparentIndex || indices[at] >= colors)
                {
                    transparent = true;
                    continue;
                }

                const uint8_t* rgb = table + indices[at] * 3;
                out[canvasX] = 0xFF000000u | (static_cast<uint32_t>(rgb[0]) << 16) | (static_cast<uint32_t>(rgb[1]) << 8) | rgb[2];
            }
        }

        image.hasAlpha = transparent;
        return ImageCodec::Result::Ok;
    }

    return ImageCodec::Result::Corrupt;
}

static void PremultiplyImage(ImageCodec::Image& image)
{
    for (uint32_t y = 0; y < image.height; ++y)
    {
        uint32_t* row = reinterpret_cast<uint32_t*>(image.pixels + static_cast<size_t>(y) * image.stride);

        for (uint32_t x = 0; x < image.width; ++x)
        {
            uint32_t pixel = row[x];
            uint32_t alpha = (pixel >> 24) & 0xFFu;

            if (alpha == 255) continue;

            if (alpha == 0)
            {
                row[x] = 0;
                continue;
            }

            uint32_t blue = ((pixel & 0xFFu) * alpha + 127) / 255;
            uint32_t green = (((pixel >> 8) & 0xFFu) * alpha + 127) / 255;
            uint32_t red = (((pixel >> 16) & 0xFFu) * alpha + 127) / 255;

            row[x] = (alpha << 24) | (red << 16) | (green << 8) | blue;
        }
    }
}

ImageCodec::Result ImageCodec::Decode(const uint8_t* bytes, size_t length, Image& image)
{
    uint32_t ignoredWidth = 0;
    uint32_t ignoredHeight = 0;
    Result outcome = Result::UnknownFormat;

    switch (Detect(bytes, length))
    {
        case Format::Png: outcome = DecodePng(bytes, length, image, false, ignoredWidth, ignoredHeight); break;
        case Format::Jpeg: outcome = DecodeJpeg(bytes, length, image, false, ignoredWidth, ignoredHeight); break;
        case Format::Webp: outcome = DecodeWebp(bytes, length, image, false, ignoredWidth, ignoredHeight); break;
        case Format::Gif: outcome = DecodeGif(bytes, length, image, false, ignoredWidth, ignoredHeight); break;
        default: return Result::UnknownFormat;
    }

    if (outcome == Result::Ok && image.hasAlpha) PremultiplyImage(image);

    return outcome;
}

ImageCodec::Result ImageCodec::MeasureOnly(const uint8_t* bytes, size_t length, uint32_t& width, uint32_t& height)
{
    Image unused;

    switch (Detect(bytes, length))
    {
        case Format::Png: return DecodePng(bytes, length, unused, true, width, height);
        case Format::Jpeg: return DecodeJpeg(bytes, length, unused, true, width, height);
        case Format::Webp: return DecodeWebp(bytes, length, unused, true, width, height);
        case Format::Gif: return DecodeGif(bytes, length, unused, true, width, height);
        default: return Result::UnknownFormat;
    }
}
