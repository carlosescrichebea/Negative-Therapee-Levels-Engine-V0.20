/*
 *  This file is part of RawTherapee.
 *
 *  Copyright (c) 2004-2010 Gabor Horvath <hgabor@rawtherapee.com>
 *
 *  RawTherapee is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  RawTherapee is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with RawTherapee.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "improcfun.h"
#include "healingsource.h"
#include "alpha.h"
#include "procparams.h"
#include "imagesource.h"
#include "imagefloat.h"
#include "rt_math.h"
#include <iostream>
#include <set>
#include <unordered_set>

namespace rtengine
{

class SpotBox;

}

namespace
{

using Boxes = std::vector<std::shared_ptr<rtengine::SpotBox>>;

/**
 * Add the spot and its dependencies to a set of dependencies.
 *
 * @param spotNum The spot's index.
 * @param dependencies A set to place the dependencies in. Spots that are
 * already in the set must have all their dependencies included already.
 * @param srcSpots Information on spot sources.
 * @param dstSpots Information on spot destinations.
 */
void addSpotDependencies(int spotNum, std::unordered_set<int> &dependencies, const Boxes &srcSpots, const Boxes &dstSpots);

/**
 * Returns the supplied spots and all their dependencies.
 *
 * @param visibleSpots The spots to get dependencies for.
 * @param srcSpots Information on spot sources.
 * @param dstSpots Information on spot destinations.
 */
std::unordered_set<int> calcSpotDependencies(const std::set<int> &visibleSpots, const Boxes &srcSpots, const Boxes &dstSpots);
}

namespace rtengine
{

class SpotBox {

public:
    enum class Type {
        SOURCE,
        TARGET,
        FINAL
    };

    struct Rectangle {
        int x1;
        int y1;
        int x2;
        int y2;

        Rectangle() : Rectangle(0, 0, 0, 0) {}
        Rectangle(int X1, int Y1, int X2, int Y2) : x1(X1), y1(Y1), x2(X2), y2(Y2) {}

        int getWidth() {
            return x2 - x1 + 1;
        }

        int getHeight() {
            return y2 - y1 + 1;
        }

        bool intersects(const Rectangle &other) const {
            return (other.x1 <= x2 && other.x2 >= x1)
                && (other.y1 <= y2 && other.y2 >= y1);
        }

        bool getIntersection(const Rectangle &other, std::unique_ptr<Rectangle> &intersection) const {
            if (intersects(other)) {
                std::unique_ptr<Rectangle> intsec(
                    new Rectangle(
                        rtengine::max(x1, other.x1),
                        rtengine::max(y1, other.y1),
                        rtengine::min(x2, other.x2),
                        rtengine::min(y2, other.y2)
                    )
                );

                if (intsec->x1 > intsec->x2 || intsec->y1 > intsec->y2) {
                    return false;
                }

                intersection = std::move(intsec);
                return true;
            }
            if (intersection) {
                // There's no intersection, we delete the Rectangle structure
                intersection.reset();
            }
            return false;
        }

        Rectangle& operator+=(const Coord &v) {
            x1 += v.x;
            y1 += v.y;
            x2 += v.x;
            y2 += v.y;
            return *this;
        }

        Rectangle& operator-=(const Coord &v) {
            x1 -= v.x;
            y1 -= v.y;
            x2 -= v.x;
            y2 -= v.y;
            return *this;
        }

        Rectangle& operator/=(int v) {
            if (v == 1) {
                return *this;
            }

            int w = x2 - x1 + 1;
            int h = y2 - y1 + 1;
            w = w / v + static_cast<bool>(w % v);
            h = h / v + static_cast<bool>(h % v);
            x1 /= v;
            y1 /= v;
            x2 = x1 + w - 1;
            y2 = y1 + h - 1;

            return *this;
        }
    };

private:
    Type type;
    Imagefloat* image;

public:
    // top/left and bottom/right coordinates of the spot in image space (at some point divided by scale factor)
    Rectangle spotArea;
    // top/left and bottom/right coordinates of the spot in scaled image space (on borders, imgArea won't cover spotArea)
    Rectangle imgArea;
    // top/left and bottom/right coordinates of useful part of the image in scaled image space (rounding error workaround)
    Rectangle intersectionArea;
    Rectangle requestArea;
    float radius;
    float featherRadius;
    bool heal = false;
    float opacity = 1.f;
    std::vector<Coord> stroke;
    Coord center;
    int skip = 1;
    Coord samplePhase;

    SpotBox (int tl_x, int tl_y, int br_x, int br_y, int radius, int feather_radius, Imagefloat* image, Type type) :
       type(type),
       image(image),
       spotArea(tl_x, tl_y, br_x, br_y),
       imgArea(spotArea),
       intersectionArea(),
       radius(radius),
       featherRadius(feather_radius)
    {}

    SpotBox (int tl_x, int tl_y, int radius, int feather_radius, Imagefloat* image, Type type) :
       type(type),
       image(image),
       spotArea(tl_x, tl_y, image ? tl_x + image->getWidth() - 1 : 0, image ? tl_y + image->getHeight() - 1 : 0),
       imgArea(spotArea),
       intersectionArea(),
       radius(radius),
       featherRadius(feather_radius)
    {}

    SpotBox (SpotEntry &spot, Type type) :
        type(type),
        image(nullptr),
        intersectionArea(),
        radius(spot.radius),
        featherRadius(int(spot.getFeatherRadius() + 0.5f))  // rounding to int before resizing
    {
        heal = spot.heal;
        opacity = spot.opacity;
        stroke = spot.stroke;
        center = type == Type::SOURCE ? spot.sourcePos : spot.targetPos;
        int left = 0, right = 0, top = 0, bottom = 0;
        if (heal) {
            for (const auto& point : stroke) {
                left = std::min(left, point.x);
                right = std::max(right, point.x);
                top = std::min(top, point.y);
                bottom = std::max(bottom, point.y);
            }
        }
        // An unmasked halo supplies Dirichlet values even for zero feather.
        const int halo = int(featherRadius) + (heal ? 2 : 0);
        spotArea = Rectangle(center.x + left - halo, center.y + top - halo,
                             center.x + right + halo, center.y + bottom + halo);
        imgArea = spotArea;
    }

    ~SpotBox() {
        if (image && type != Type::FINAL) {
            delete image;
        }
    }

    SpotBox& operator /=(int v) {
        if (v == 1) {
            return *this;
        }
        if (heal) {
            spotArea -= samplePhase;
            imgArea -= samplePhase;
        }
        spotArea /= v;
        imgArea /= v;
        radius /= float(v);
        featherRadius = heal ? featherRadius / float(v) : getWidth() / 2.f;
        skip = v;
        // intersectionArea doesn't need resize, because it's set after resizing
        return *this;
    }

    void alignHealingSamples(int v, const Coord& phase, int width, int height) {
        if (!heal || v == 1) {
            return;
        }
        // Match the destination preview's sampling lattice. Translate that
        // lattice to the source so corresponding samples share the same mask.
        samplePhase = phase;
        auto align = [v](int coordinate, int origin) {
            return origin + int(std::floor(double(coordinate-origin)/v))*v;
        };
        spotArea.x1 = align(spotArea.x1,phase.x);
        spotArea.y1 = align(spotArea.y1,phase.y);
        spotArea.x2 = align(spotArea.x2,phase.x) + v - 1;
        spotArea.y2 = align(spotArea.y2,phase.y) + v - 1;
        imgArea.x1 = std::max(phase.x,align(imgArea.x1,phase.x));
        imgArea.y1 = std::max(phase.y,align(imgArea.y1,phase.y));
        imgArea.x2 = std::min(width-1,align(imgArea.x2,phase.x)+v-1);
        imgArea.y2 = std::min(height-1,align(imgArea.y2,phase.y)+v-1);
    }

    int getWidth() {
        return spotArea.getWidth();
    }

    int getHeight() {
        return spotArea.getHeight();
    }

    int getImageWidth() {
        return imgArea.getWidth();
    }

    int getImageHeight() {
        return imgArea.getHeight();
    }

    int getIntersectionWidth() {
        return intersectionArea.getWidth();
    }

    int getIntersectionHeight() {
        return intersectionArea.getHeight();
    }

    bool checkImageSize() {
        if (!image || getImageWidth() != image->getWidth() || getImageHeight() != image->getHeight()) {
            return false;
        }
        return true;
    }

    void tuneImageSize() {
        if (!image) {
            return;
        }
        if (getImageWidth() > image->getWidth()) {
            imgArea.x2 = imgArea.x1 + image->getWidth() - 1;
        }
        if (getImageHeight() > image->getHeight()) {
            imgArea.y2 = imgArea.y1 + image->getHeight() - 1;
        }
    }

    Imagefloat *getImage() {  // TODO: this should send back a const value, but getImage don't want it to be const...
        return image;
    }

    void freeImage() {
        if (type != Type::FINAL) {
            delete image;
            image = nullptr;
        }
    }

    void allocImage() {
        int newW = imgArea.x2 - imgArea.x1 + 1;
        int newH = imgArea.y2 - imgArea.y1 + 1;

        if (image && type != Type::FINAL && (image->getWidth() != newW || image->getHeight() != newH)) {
            delete image;
            image = nullptr;
        }
        if (image == nullptr) {
            image = new Imagefloat(newW, newH);
        }
    }

    bool spotIntersects(const SpotBox &other) const {
        return spotArea.intersects(other.spotArea);
    }

    bool getSpotIntersection(const SpotBox &other, std::unique_ptr<Rectangle> &intersection) const {
        return spotArea.getIntersection(other.spotArea, intersection);
    }

    bool imageIntersects(const SpotBox &other, bool atDestLocation=false) const {
        if (atDestLocation) {
            Coord v(other.spotArea.x1 - spotArea.x1, other.spotArea.y1 - spotArea.y1);
            Rectangle imgArea2(imgArea.x1, imgArea.y1, imgArea.x2, imgArea.y2);
            imgArea2 += v;
            return imgArea2.intersects(other.imgArea);
        }
        return imgArea.intersects(other.imgArea);
    }

    bool mutuallyClipImageArea(SpotBox &other) {
        Coord v(other.spotArea.x1 - spotArea.x1, other.spotArea.y1 - spotArea.y1);
        Rectangle imgArea2 = imgArea;
        imgArea2 += v;
        std::unique_ptr<Rectangle> intersection;
        if (!imgArea2.getIntersection(other.imgArea, intersection)) {
            return false;
        }
        other.intersectionArea = *intersection;
        Coord v2(-v.x, -v.y);
        *intersection -= v;
        intersectionArea = *intersection;
        return true;
    }

    bool setIntersectionWith(const SpotBox &other) {
        if (!spotIntersects(other)) {
            return false;
        }
        imgArea.x1 = rtengine::max(spotArea.x1, other.spotArea.x1);
        imgArea.x2 = rtengine::min(spotArea.x2, other.spotArea.x2);
        imgArea.y1 = rtengine::max(spotArea.y1, other.spotArea.y1);
        imgArea.y2 = rtengine::min(spotArea.y2, other.spotArea.y2);
        if (imgArea.x1 > imgArea.x2 || imgArea.y1 > imgArea.y2) {
            return false;
        }
        return true;
    }

    bool healIntersectionWith(SpotBox &destBox) {
        const int width = getIntersectionWidth(), height = getIntersectionHeight();
        if (width <= 0 || height <= 0) {
            return false;
        }
        const int sx = intersectionArea.x1 - imgArea.x1;
        const int sy = intersectionArea.y1 - imgArea.y1;
        const int tx = destBox.intersectionArea.x1 - destBox.imgArea.x1;
        const int ty = destBox.intersectionArea.y1 - destBox.imgArea.y1;
        std::vector<float> mask(size_t(width) * height, 0.f);
        std::vector<float> difference(size_t(width) * height * 3);
        // Rasterize a union of capsules, bounded per segment. Unlike independent
        // dabs, the whole stroke has one solve and no internal blend seams.
        Coord previous;
        auto rasterize = [&](const Coord& next) {
            const float ax = float(center.x + previous.x - samplePhase.x) / skip - intersectionArea.x1;
            const float ay = float(center.y + previous.y - samplePhase.y) / skip - intersectionArea.y1;
            const float bx = float(center.x + next.x - samplePhase.x) / skip - intersectionArea.x1;
            const float by = float(center.y + next.y - samplePhase.y) / skip - intersectionArea.y1;
            healing::rasterizeSegment(mask,width,height,ax,ay,bx,by,radius,featherRadius);
            previous = next;
        };
        rasterize(Coord(0, 0));
        for (const auto& point : stroke) {
            rasterize(point);
        }
        Imagefloat* target = destBox.image;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t i = 3*(size_t(y)*width+x);
                difference[i] = target->r(ty+y,tx+x) - image->r(sy+y,sx+x);
                difference[i+1] = target->g(ty+y,tx+x) - image->g(sy+y,sx+x);
                difference[i+2] = target->b(ty+y,tx+x) - image->b(sy+y,sx+x);
            }
        }
        healing::solve(difference, mask, width, height);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t k = size_t(y)*width+x;
                const float alpha = mask[k] * opacity;
                target->r(ty+y,tx+x) += alpha * (image->r(sy+y,sx+x) + difference[3*k] - target->r(ty+y,tx+x));
                target->g(ty+y,tx+x) += alpha * (image->g(sy+y,sx+x) + difference[3*k+1] - target->g(ty+y,tx+x));
                target->b(ty+y,tx+x) += alpha * (image->b(sy+y,sx+x) + difference[3*k+2] - target->b(ty+y,tx+x));
            }
        }
        return true;
    }

    bool processIntersectionWith(SpotBox &destBox) {
        Imagefloat *dstImg = destBox.image;

        if (image == nullptr || dstImg == nullptr) {
            std::cerr << "One of the source or destination SpotBox image is missing !" << std::endl;
            return false;
        }

        if (heal) {
            return healIntersectionWith(destBox);
        }

        int srcImgY = intersectionArea.y1 - imgArea.y1;
        int dstImgY = destBox.intersectionArea.y1 - destBox.imgArea.y1;
        for (int y = intersectionArea.y1; y <= intersectionArea.y2; ++y) {
            float  dy = float(y - spotArea.y1) - featherRadius;

            int srcImgX = intersectionArea.x1 - imgArea.x1;
            int dstImgX = destBox.intersectionArea.x1 - destBox.imgArea.x1;
            for (int x = intersectionArea.x1; x <= intersectionArea.x2; ++x) {
                float dx = float(x - spotArea.x1) - featherRadius;
                float r = sqrt(dx * dx + dy * dy);

                if (r >= featherRadius) {
                    ++srcImgX;
                    ++dstImgX;
                    continue;
                }
                if (r <= radius) {
                    dstImg->r(dstImgY, dstImgX) = image->r(srcImgY, srcImgX);
                    dstImg->g(dstImgY, dstImgX) = image->g(srcImgY, srcImgX);
                    dstImg->b(dstImgY, dstImgX) = image->b(srcImgY, srcImgX);
                } else {
                    float opacity = (featherRadius - r) / (featherRadius - radius);
                    dstImg->r(dstImgY, dstImgX) = (image->r(srcImgY, srcImgX) - dstImg->r(dstImgY, dstImgX)) * opacity + dstImg->r(dstImgY,dstImgX);
                    dstImg->g(dstImgY, dstImgX) = (image->g(srcImgY, srcImgX) - dstImg->g(dstImgY, dstImgX)) * opacity + dstImg->g(dstImgY,dstImgX);
                    dstImg->b(dstImgY, dstImgX) = (image->b(srcImgY, srcImgX) - dstImg->b(dstImgY, dstImgX)) * opacity + dstImg->b(dstImgY,dstImgX);
                }
                ++srcImgX;
                ++dstImgX;
            }
            ++srcImgY;
            ++dstImgY;
        }

        return true;
    }

    // Transfer the reader-resolution repair to the rough preview. Fully covered
    // preview cells are replaced with the average of the corrected reader pixels;
    // blending a correction delta into an independently downsampled defect can
    // leave the original defect visible as a ghost during panning.
    void mergeReducedPatch(Imagefloat* preview, const Imagefloat& before,
                           const PreviewProps& pp, int fullWidth, int fullHeight) const
    {
        const int step = pp.getSkip();
        const int firstX = std::max(0, (imgArea.x1 - pp.getX()) / step);
        const int firstY = std::max(0, (imgArea.y1 - pp.getY()) / step);
        const int lastX = std::min(preview->getWidth()-1, (imgArea.x2-pp.getX()) / step);
        const int lastY = std::min(preview->getHeight()-1, (imgArea.y2-pp.getY()) / step);
        for (int y = firstY; y <= lastY; ++y) {
            const int cellY = pp.getY() + y * step;
            const int cellHeight = std::min(step, fullHeight-cellY);
            for (int x = firstX; x <= lastX; ++x) {
                const int cellX = pp.getX() + x * step;
                const int cellWidth = std::min(step, fullWidth-cellX);
                const int x0 = std::max(cellX,imgArea.x1), x1 = std::min(cellX+cellWidth-1,imgArea.x2);
                const int y0 = std::max(cellY,imgArea.y1), y1 = std::min(cellY+cellHeight-1,imgArea.y2);
                if (x1 < x0 || y1 < y0) {
                    continue;
                }
                double red = 0., green = 0., blue = 0., oldRed = 0., oldGreen = 0., oldBlue = 0.;
                for (int py = y0; py <= y1; ++py) {
                    for (int px = x0; px <= x1; ++px) {
                        const int iy = py-imgArea.y1, ix = px-imgArea.x1;
                        red += image->r(iy,ix);
                        green += image->g(iy,ix);
                        blue += image->b(iy,ix);
                        oldRed += before.r(iy,ix);
                        oldGreen += before.g(iy,ix);
                        oldBlue += before.b(iy,ix);
                    }
                }
                const double area = cellWidth * cellHeight;
                const int covered = (x1-x0+1) * (y1-y0+1);
                if (covered == area) {
                    preview->r(y,x) = red / area;
                    preview->g(y,x) = green / area;
                    preview->b(y,x) = blue / area;
                } else {
                    preview->r(y,x) += (red-oldRed) / area;
                    preview->g(y,x) += (green-oldGreen) / area;
                    preview->b(y,x) += (blue-oldBlue) / area;
                }
            }
        }
    }

    // Copy the intersecting part
    bool copyImgTo(SpotBox &destBox) {
        Imagefloat *destImg = destBox.image;

        if (image == nullptr || destImg == nullptr) {
            std::cerr << "One of the source or destination SpotBox image is missing !" << std::endl;
            return false;
        }

        std::unique_ptr<Rectangle> intersection;

        if (!intersectionArea.getIntersection(destBox.intersectionArea, intersection)) {
            return false;
        }

        Imagefloat *srcImg = image;
        Imagefloat *dstImg = destBox.image;

        int srcImgY = intersection->y1 - imgArea.y1;
        int dstImgY = intersection->y1 - destBox.imgArea.y1;
        for (int y = intersection->y1; y <= intersection->y2; ++y) {
            int srcImgX = intersection->x1 - imgArea.x1;
            int dstImgX = intersection->x1 - destBox.imgArea.x1;

            for (int x = intersection->x1; x <= intersection->x2; ++x) {
                dstImg->r(dstImgY, dstImgX) = srcImg->r(srcImgY, srcImgX);
                dstImg->g(dstImgY, dstImgX) = srcImg->g(srcImgY, srcImgX);
                dstImg->b(dstImgY, dstImgX) = srcImg->b(srcImgY, srcImgX);
                ++srcImgX;
                ++dstImgX;
            }
            ++srcImgY;
            ++dstImgY;
        }

        return true;
    }
};

namespace {

bool selectHealingSource(SpotEntry& entry, ImageSource* source, int width, int height,
                         const ColorTemp& wb, int transform, const ProcParams& params)
{
    int left = entry.targetPos.x, right = left, top = entry.targetPos.y, bottom = top;
    for (const auto& point : entry.stroke) {
        left = std::min(left,entry.targetPos.x+point.x);
        right = std::max(right,entry.targetPos.x+point.x);
        top = std::min(top,entry.targetPos.y+point.y);
        bottom = std::max(bottom,entry.targetPos.y+point.y);
    }
    const int outer = int(std::ceil(entry.getFeatherRadius()));
    const int search = std::max(32,6*outer);
    const int x0 = std::max(0,left-outer-search-2), y0 = std::max(0,top-outer-search-2);
    const int x1 = std::min(width-1,right+outer+search+2), y1 = std::min(height-1,bottom+outer+search+2);
    if (x1 < x0 || y1 < y0) {
        return false;
    }
    // Independent of the requested preview skip, bounded to ~384x384 samples.
    const int skip = std::max(1,(std::max(x1-x0+1,y1-y0+1)+383)/384);
    PreviewProps request(x0,y0,x1-x0+1,y1-y0+1,skip);
    int w,h;
    source->getSize(request,w,h);
    Imagefloat neighborhood(w,h);
    source->getImage(wb,transform,&neighborhood,request,params.toneCurve,params.raw);
    std::vector<float> rgb(size_t(w)*h*3), mask(size_t(w)*h,0.f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = 3*(size_t(y)*w+x);
            rgb[i] = neighborhood.r(y,x);
            rgb[i+1] = neighborhood.g(y,x);
            rgb[i+2] = neighborhood.b(y,x);
        }
    }
    Coord previous;
    auto segment = [&](const Coord& next) {
        healing::rasterizeSegment(mask,w,h,
            float(entry.targetPos.x+previous.x-x0)/skip, float(entry.targetPos.y+previous.y-y0)/skip,
            float(entry.targetPos.x+next.x-x0)/skip, float(entry.targetPos.y+next.y-y0)/skip,
            std::max(1.f,float(entry.radius)/skip), std::max(1.f,float(outer)/skip));
        previous = next;
    };
    segment(Coord(0,0));
    for (const auto& point : entry.stroke) {
        segment(point);
    }
    const auto offset = healing::chooseSource(rgb,mask,w,h,std::max(1,search/skip));
    if (!offset.found) {
        return false;
    }
    entry.sourcePos = entry.targetPos + Coord(offset.x*skip,offset.y*skip);
    return true;
}

} // namespace

bool ImProcFunctions::resolveHealingSource(SpotEntry& entry, ImageSource* source, const ColorTemp& wb, int transform)
{
    if (!source || !entry.heal) {
        return false;
    }
    if (!entry.autoSource) {
        return true;
    }
    int width,height;
    source->getFullSize(width,height,transform);
    return selectHealingSource(entry,source,width,height,wb,transform,*params);
}

void ImProcFunctions::removeSpots (Imagefloat* img, ImageSource* imgsrc, const std::vector<SpotEntry> &entries, const PreviewProps &pp, const ColorTemp &currWB, const ColorManagementParams *cmp, int tr)
{
    // Heal once in image space and reduce the merged result. Solving separately
    // at each preview scale changes the transported texture and feather edge,
    // making repairs appear to float when switching to the rough panning image.
    // Only contributing source/target rectangles are rendered at full resolution.
    const bool reduceMerged = pp.getSkip() > 1 && std::any_of(entries.begin(), entries.end(),
        [](const SpotEntry& entry) { return entry.heal; });
    const int processingSkip = reduceMerged ? 1 : pp.getSkip();

    //Get the clipped image areas (src & dst) from the source image

    std::vector< std::shared_ptr<SpotBox> > srcSpotBoxs;
    std::vector< std::shared_ptr<SpotBox> > dstSpotBoxs;
    int fullImgWidth = 0;
    int fullImgHeight = 0;
    imgsrc->getFullSize(fullImgWidth, fullImgHeight, tr);
    SpotBox fullImageBox(0, 0, fullImgWidth - 1, fullImgHeight - 1, 0, 0, nullptr, SpotBox::Type::FINAL);
    SpotBox cropBox(pp.getX(), pp.getY(),
                    reduceMerged ? std::min(fullImgWidth-1, pp.getX()+img->getWidth()*pp.getSkip()-1)
                                 : pp.getX()+pp.getWidth()-1,
                    reduceMerged ? std::min(fullImgHeight-1, pp.getY()+img->getHeight()*pp.getSkip()-1)
                                 : pp.getY()+pp.getHeight()-1,
                    0, 0, img, SpotBox::Type::FINAL);

    // Resolve automatic origins only for possibly contributing repairs. Until
    // the source is known, its conservative footprint is the target rectangle
    // expanded by the bounded search radius. This also includes repairs that a
    // later automatic/manual source could depend on, including off-screen ones.
    Boxes possibleSources, possibleTargets;
    std::set<int> possiblyVisible;
    for (size_t index = 0; index < entries.size(); ++index) {
        auto entry = entries[index];
        if (entry.heal && entry.autoSource) {
            entry.sourcePos = entry.targetPos;
        }
        std::shared_ptr<SpotBox> source(new SpotBox(entry,SpotBox::Type::SOURCE));
        std::shared_ptr<SpotBox> target(new SpotBox(entry,SpotBox::Type::TARGET));
        const int expansion = pp.getSkip() + (entry.heal && entry.autoSource ?
            std::max(32,6*int(std::ceil(entry.getFeatherRadius()))) : 0);
        source->spotArea.x1 -= expansion; source->spotArea.x2 += expansion;
        source->spotArea.y1 -= expansion; source->spotArea.y2 += expansion;
        source->imgArea = source->spotArea;
        target->spotArea.x1 -= pp.getSkip(); target->spotArea.x2 += pp.getSkip();
        target->spotArea.y1 -= pp.getSkip(); target->spotArea.y2 += pp.getSkip();
        target->imgArea = target->spotArea;
        if (target->spotIntersects(cropBox)) {
            possiblyVisible.insert(index);
        }
        possibleSources.push_back(source);
        possibleTargets.push_back(target);
    }
    const auto possibleDependencies = calcSpotDependencies(possiblyVisible,possibleSources,possibleTargets);
    possibleSources.clear();
    possibleTargets.clear();

    std::set<int> visibleSpots;   // list of dest spots intersecting the preview's crop
    // Determine visibility and dependencies using geometry before fetching pixels.
    for (size_t index = 0; index < entries.size(); ++index) {
        if (!possibleDependencies.count(index)) {
            continue;
        }
        auto entry = entries[index];
        if (entry.heal && entry.autoSource && !selectHealingSource(entry,imgsrc,fullImgWidth,fullImgHeight,currWB,tr,*params)) {
            continue;
        }
        std::shared_ptr<SpotBox> source(new SpotBox(entry, SpotBox::Type::SOURCE));
        std::shared_ptr<SpotBox> target(new SpotBox(entry, SpotBox::Type::TARGET));
        if (!source->setIntersectionWith(fullImageBox) || !target->setIntersectionWith(fullImageBox)
            || !source->imageIntersects(*target, true)) {
            continue;
        }
        const bool visible = target->spotIntersects(cropBox);
        const int skip = processingSkip;
        auto phase = [skip](int position) { return (position % skip + skip) % skip; };
        const Coord targetPhase(phase(pp.getX()),phase(pp.getY()));
        const Coord sourcePhase(phase(pp.getX()+entry.sourcePos.x-entry.targetPos.x),
                                phase(pp.getY()+entry.sourcePos.y-entry.targetPos.y));
        source->alignHealingSamples(skip,sourcePhase,fullImgWidth,fullImgHeight);
        target->alignHealingSamples(skip,targetPhase,fullImgWidth,fullImgHeight);
        source->requestArea = source->imgArea;
        target->requestArea = target->imgArea;
        *source /= processingSkip;
        *target /= processingSkip;
        if (!source->mutuallyClipImageArea(*target)) {
            continue;
        }
        if (visible) {
            visibleSpots.insert(srcSpotBoxs.size());
        }
        srcSpotBoxs.push_back(source);
        dstSpotBoxs.push_back(target);
    }

    // Construct list of upstream dependencies

    std::unordered_set<int> requiredSpotsSet = calcSpotDependencies(visibleSpots, srcSpotBoxs, dstSpotBoxs);
    std::vector<int> requiredSpots(requiredSpotsSet.size());
    std::copy(requiredSpotsSet.begin(), requiredSpotsSet.end(), requiredSpots.begin());
    std::sort(requiredSpots.begin(), requiredSpots.end());

    for (int index : requiredSpots) {
        for (auto box : {srcSpotBoxs[index], dstSpotBoxs[index]}) {
            // Request the original full-resolution rectangle; getImage handles
            // preview downsampling. Pixel buffers are only allocated for repairs
            // contributing to this preview/export region.
            PreviewProps region(box->requestArea.x1, box->requestArea.y1,
                                box->requestArea.getWidth(), box->requestArea.getHeight(), processingSkip);
            box->allocImage();
            imgsrc->getImage(currWB, tr, box->getImage(), region, params->toneCurve, params->raw);
            if (cmp) {
                imgsrc->convertColorSpace(box->getImage(), *cmp, currWB);
            }
            assert(box->checkImageSize());
        }
    }

    cropBox /= processingSkip;
    if (!reduceMerged) {
        cropBox.tuneImageSize();
    }
    cropBox.intersectionArea = cropBox.imgArea;

    // Process spots and copy them downstream

    for (auto i = requiredSpots.begin(); i != requiredSpots.end(); i++) {
        // Record only this repair's contribution. Later overlapping repairs
        // already include earlier ones through dependency propagation, so adding
        // their complete pixels again would double-count the earlier correction.
        std::unique_ptr<Imagefloat> before;
        if (reduceMerged && visibleSpots.count(*i)) {
            const auto target = dstSpotBoxs.at(*i)->getImage();
            before.reset(new Imagefloat(target->getWidth(), target->getHeight()));
            target->copyData(before.get());
        }
        // Process
        srcSpotBoxs.at(*i)->processIntersectionWith(*dstSpotBoxs.at(*i));

        // Propagate
        std::set<int> positiveSpots;  // For DEBUG purpose only !
        auto j = i;
        ++j;
        while (j != requiredSpots.end()) {
            bool intersectionFound = false;
            int i_ = *i;
            int j_ = *j;
            intersectionFound |= dstSpotBoxs.at(i_)->copyImgTo(*srcSpotBoxs.at(j_));
            intersectionFound |= dstSpotBoxs.at(i_)->copyImgTo(*dstSpotBoxs.at(j_));
            if (intersectionFound) {
                positiveSpots.insert(j_);
            }
            ++j;
        }
        if (visibleSpots.count(*i)) {
            if (reduceMerged) {
                dstSpotBoxs.at(*i)->mergeReducedPatch(img, *before, pp, fullImgWidth, fullImgHeight);
            } else {
                dstSpotBoxs.at(*i)->copyImgTo(cropBox);
            }
        }
        // All downstream copies have been made; release this repair's pixels.
        srcSpotBoxs.at(*i)->freeImage();
        dstSpotBoxs.at(*i)->freeImage();
    }

}

}

namespace
{

void addSpotDependencies(int spotNum, std::unordered_set<int> &dependencies, const Boxes &srcSpots, const Boxes &dstSpots)
{
    dependencies.insert(spotNum);

    // Our spot can depend on previous spots.
    for (int i = spotNum - 1; i >= 0; --i) {
        if (dependencies.find(i) != dependencies.end()) {
            continue; // Spot already has its dependencies added.
        }

        // Check if our spot depends on this previous spot.
        if (srcSpots.at(spotNum)->imageIntersects(*dstSpots.at(i))
            || dstSpots.at(spotNum)->imageIntersects(*dstSpots.at(i))) {
            // If so, add it and its dependencies.
            addSpotDependencies(i, dependencies, srcSpots, dstSpots);
        }
    }
}

std::unordered_set<int> calcSpotDependencies(const std::set<int> &visibleSpots, const Boxes &srcSpots, const Boxes &dstSpots)
{
    std::unordered_set<int> dependencies;
    std::vector<int> visibleSpotsOrdered(visibleSpots.size());

    std::copy(visibleSpots.begin(), visibleSpots.end(), visibleSpotsOrdered.begin());
    std::sort(visibleSpotsOrdered.begin(), visibleSpotsOrdered.end());

    // Add dependencies, starting with the last spot.
    for (auto i = visibleSpotsOrdered.crbegin(); i != visibleSpotsOrdered.crend(); ++i) {
        if (dependencies.find(*i) != dependencies.end()) {
            continue; // Spot already has its dependencies added.
        }
        addSpotDependencies(*i, dependencies, srcSpots, dstSpots);
    }

    return dependencies;
}

}
