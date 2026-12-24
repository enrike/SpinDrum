/*
    ixi audio — a picture of the user's behind the field (guide §3, SETTINGS, "Background image"; from SpinDrum).
    SPDX-License-Identifier: GPL-3.0-or-later

    pack() reads a PNG or JPG file, turns it the way its camera says (EXIF), makes it smaller and gives the copy that
    sessions carry: a data URL of up to 1600 px and about 600 000 characters. unpack() reads one back. Both take a while:
    run them off the message and audio threads. draw() paints it over the background colour; do it once, into a cached
    layer. Images are kept by `id`, a hash of the data, so that the state holds each one once.
*/
#pragma once

#include <JuceHeader.h>

namespace ixi
{
struct BackImage
{
    static constexpr int kMaxSide = 1600, kMaxChars = 600000;
    static constexpr float kDefaultAmount = 0.35f;
    static constexpr const char* kExtensions = "png;jpg;jpeg";
    static constexpr const char* kPatterns = "*.png;*.jpg;*.jpeg;*.PNG;*.JPG;*.JPEG";   // upper case too: README §10

    struct Packed
    {
        juce::String id, data;
        juce::Image image;
        float brightness = 1.0f, cover = 1.0f;   // average brightness and opacity: for the ink of what goes on top
        bool ok() const { return image.isValid(); }
    };

    static juce::String idOf (const juce::String& data) { return "i" + juce::String::toHexString (data.hashCode64()); }

    static Packed pack (const juce::File& file)
    {
        juce::MemoryBlock bytes;
        if (file.getSize() > 100 * 1024 * 1024 || ! file.loadFileAsData (bytes)) return {};
        return finish (decode (bytes), {});
    }

    static Packed unpack (const juce::String& data)
    {
        const int comma = data.indexOfChar (',');
        if (data.length() > 8 * kMaxChars || ! data.startsWith ("data:image/") || comma < 0) return {};
        juce::MemoryOutputStream bytes;
        if (! juce::Base64::convertFromBase64 (bytes, data.substring (comma + 1))) return {};
        return finish (decode (bytes.getMemoryBlock()), data);
    }

    /** Stretch: each item stays on the same point of the image at any window size. Crop: fills it, keeping the proportions. */
    static void draw (juce::Graphics& g, juce::Rectangle<float> area, const juce::Image& image, float amount, bool crop)
    {
        if (! image.isValid() || amount <= 0) return;
        const juce::Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (juce::jmin (1.0f, amount));
        g.drawImage (image, area, crop ? juce::RectanglePlacement (juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination)
                                       : juce::RectanglePlacement (juce::RectanglePlacement::stretchToFit));
    }

private:
    struct Header { int w = 0, h = 0, orientation = 1; };

    /** Size and orientation, before decoding: a small damaged file can claim a picture that does not fit in memory. */
    static Header readHeader (const juce::uint8* d, size_t n)
    {
        Header r;
        auto be16 = [d] (size_t i) { return (int) ((d[i] << 8) | d[i + 1]); };
        static const juce::uint8 png[] = { 0x89, 'P', 'N', 'G' };
        if (n > 24 && std::equal (png, png + 4, d))
        {
            r.w = be16 (16) > 0 ? 0 : be16 (18);   // over 65535: refused
            r.h = be16 (20) > 0 ? 0 : be16 (22);
            return r;
        }
        if (n < 4 || d[0] != 0xff || d[1] != 0xd8) return r;
        for (size_t i = 2; i + 9 < n;)
        {
            if (d[i] != 0xff) return r;
            const int marker = d[i + 1];
            if (marker == 0xff) { ++i; continue; }
            const size_t len = (size_t) be16 (i + 2);
            if (len < 2) return r;
            if (marker == 0xe1) r.orientation = exifOrientation (d + i + 4, juce::jmin (len - 2, n - i - 4));
            if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc)
            {
                r.h = be16 (i + 5);
                r.w = be16 (i + 7);
                return r;
            }
            i += 2 + len;
        }
        return r;
    }

    static int exifOrientation (const juce::uint8* d, size_t n)
    {
        if (n < 14 || std::memcmp (d, "Exif\0\0", 6) != 0) return 1;
        d += 6; n -= 6;
        const bool little = d[0] == 'I';
        auto u16 = [&] (size_t i) { return (size_t) (little ? d[i] | (d[i + 1] << 8) : (d[i] << 8) | d[i + 1]); };
        auto u32 = [&] (size_t i) { return little ? u16 (i) | (u16 (i + 2) << 16) : (u16 (i) << 16) | u16 (i + 2); };
        const size_t ifd = u32 (4);
        if (ifd > n || n - ifd < 2) return 1;
        const size_t count = u16 (ifd);
        for (size_t k = 0, at = ifd + 2; k < count && at + 12 <= n; ++k, at += 12)
            if (u16 (at) == 0x0112) { const int o = (int) u16 (at + 8); return o >= 1 && o <= 8 ? o : 1; }
        return 1;
    }

    static juce::Image decode (const juce::MemoryBlock& bytes)
    {
        const auto h = readHeader (static_cast<const juce::uint8*> (bytes.getData()), bytes.getSize());
        if (h.w < 1 || h.h < 1 || (juce::int64) h.w * h.h > 100 * 1000 * 1000) return {};
        try
        {
            auto image = juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getSize());
            if (! image.isValid()) return {};
            // plain memory: safe to use away from the message thread on every platform
            image = juce::SoftwareImageType().convert (image);
            return upright (shrink (image, kMaxSide), h.orientation);
        }
        catch (const std::bad_alloc&) { return {}; }
    }

    static juce::Image shrink (juce::Image image, int side)
    {
        auto longest = [&image] { return juce::jmax (image.getWidth(), image.getHeight()); };
        while (longest() > side * 2)   // by halves first, or thin lines (a score's) get lost
            image = image.rescaled (juce::jmax (1, image.getWidth() / 2), juce::jmax (1, image.getHeight() / 2), juce::Graphics::highResamplingQuality);
        if (longest() <= side) return image;
        const double k = side / (double) longest();
        return image.rescaled (juce::jmax (1, juce::roundToInt (image.getWidth() * k)), juce::jmax (1, juce::roundToInt (image.getHeight() * k)),
                               juce::Graphics::highResamplingQuality);
    }

    /** JUCE ignores the EXIF orientation: without this the photos of a phone would lie on their side. */
    static juce::Image upright (const juce::Image& src, int o)
    {
        if (o <= 1) return src;
        const int W = src.getWidth(), H = src.getHeight(), w = o >= 5 ? H : W, h = o >= 5 ? W : H;
        juce::Image out (src.getFormat(), w, h, true, juce::SoftwareImageType());
        const juce::Image::BitmapData from (src, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const int a = o >= 5 ? y : x, b = o >= 5 ? x : y;
                const int sx = (o == 2 || o == 3 || o == 7 || o == 8) ? W - 1 - a : a;
                const int sy = (o == 3 || o == 4 || o == 6 || o == 7) ? H - 1 - b : b;
                std::memcpy (to.getPixelPointer (x, y), from.getPixelPointer (sx, sy), (size_t) from.pixelStride);
            }
        return out;
    }

    static juce::String encode (const juce::Image& image, bool transparent)
    {
        juce::MemoryOutputStream bytes;
        if (transparent) juce::PNGImageFormat().writeImageToStream (image, bytes);
        else
        {
            juce::JPEGImageFormat jpeg;
            jpeg.setQuality (0.82f);
            jpeg.writeImageToStream (image, bytes);
        }
        return (transparent ? "data:image/png;base64," : "data:image/jpeg;base64,") + juce::Base64::toBase64 (bytes.getData(), bytes.getDataSize());
    }

    /** `data` empty: makes the copy for the sessions. */
    static Packed finish (juce::Image image, juce::String data)
    {
        if (! image.isValid()) return {};
        Packed p;
        double light = 0, alpha = 0;
        int count = 0, minAlpha = 255;
        {
            const juce::Image::BitmapData px (image, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < px.height; ++y)
                for (int x = 0; x < px.width; ++x)
                {
                    const auto c = px.getPixelColour (x, y);
                    minAlpha = juce::jmin (minAlpha, (int) c.getAlpha());
                    if ((x | y) % 8 != 0) continue;
                    light += c.getPerceivedBrightness() * c.getFloatAlpha();
                    alpha += c.getFloatAlpha();
                    ++count;
                }
        }
        const bool transparent = minAlpha < 255;
        if (alpha > 0) p.brightness = (float) (light / alpha);
        p.cover = (float) (alpha / juce::jmax (1, count));
        if (data.isEmpty())
        {
            if (! transparent) image = image.convertedToFormat (juce::Image::RGB);
            data = encode (image, transparent);
            for (int side = juce::jmax (image.getWidth(), image.getHeight()); data.length() > kMaxChars && side > 200;)
            {
                side = juce::roundToInt (side * 0.85);
                image = shrink (image, side);
                data = encode (image, transparent);
            }
        }
        p.id = idOf (data);
        p.data = std::move (data);
        p.image = image;
        return p;
    }
};
} // namespace ixi
