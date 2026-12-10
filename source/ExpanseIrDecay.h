#pragma once
#include "ExpanseRoomResponse.h"
#include <vector>

namespace expansefx::reverb
{
// Display-only energy of the edited IR at 0.25 ms intervals. Constructed on
// the IR loader worker; immutable when published. No kernel rebuild for SHAPE.
class IrDecayEnergy
{
public:
    static constexpr int rate = 4000;
    IrDecayEnergy(int samples, double sampleRate)
        : cells(static_cast<std::size_t>(std::max(1.0, std::ceil(samples * double(rate) / sampleRate))), 0.0),
          cellScale(double(rate) / sampleRate) {}

    void add(int sample, double energy) noexcept
    {
        const auto cell = std::min(cells.size() - 1, static_cast<std::size_t>(sample * cellScale));
        cells[cell] += energy;
    }

    Response shapedResponse(const Response& original, ShapeSettings settings) const noexcept
    {
        if (settings.mode == ShapeMode::natural || (settings.mode == ShapeMode::contour && settings.neutralContour()) || original.seconds <= 0.0f) return original;
        Response result = original;
        WetShape shape;
        shape.prepare(rate, settings);
        std::array<double, Response::bins> energy {};
        std::array<std::size_t, Response::bins> boundaries {};
        for (std::size_t i = 0; i < boundaries.size(); ++i)
            boundaries[i] = static_cast<std::size_t>(std::ceil(rate * Response::timeAtFraction(
                float(i) / float(Response::bins - 1), std::max(Response::maximumSeconds, original.seconds))));
        std::size_t bin = 0;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            while (bin + 1 < energy.size() && i >= boundaries[bin + 1]) ++bin;
            const float impulse = i == 0 ? 1.0f : 0.0f;
            const double gain = shape.next(impulse, impulse);
            energy[bin] += cells[i] * gain * gain;
        }
        double remaining = 0.0;
        for (std::size_t i = energy.size(); i-- > 0;)
        { remaining += energy[i]; energy[i] = remaining; }
        if (remaining <= 1.0e-30)
        { result.db.fill(-60.0f); return result; }
        for (std::size_t i = 0; i < energy.size(); ++i)
            result.db[i] = static_cast<float>(std::clamp(10.0 * std::log10(
                std::max(1.0e-30, energy[i]) / remaining), -60.0, 0.0));
        return result;
    }
private:
    std::vector<double> cells;
    double cellScale;
};
}
