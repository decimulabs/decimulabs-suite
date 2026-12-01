// Imprime la curva analógica de un juego de bandas (para comparar con mediciones hechas en un DAW).
// Uso: CurvePrint "shape,slope,freq,gain,q;shape,slope,freq,gain,q;..."
#include "CincelFilters.h"
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace cincel;

int main(int argc, char** argv)
{
    if (argc < 2)
        return 1;
    std::vector<AnalogDesign> d;
    std::stringstream ss(argv[1]);
    std::string item;
    while (std::getline(ss, item, ';'))
    {
        int sh = 0, sl = 0;
        double f = 0, g = 0, q = 1;
        if (std::sscanf(item.c_str(), "%d,%d,%lf,%lf,%lf", &sh, &sl, &f, &g, &q) == 5)
            d.push_back(designBand((Shape) sh, sl, f, g, q));
    }
    const double freqs[] = { 20, 31.5, 50, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000,
                             2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 18000, 20000 };
    std::printf("{");
    bool firstOut = true;
    for (double hz : freqs)
    {
        double db = 0.0;
        for (const auto& a : d)
            db += 20.0 * std::log10(a.magnitude(hz) + 1.0e-12);
        std::printf("%s\"%g\":%.2f", firstOut ? "" : ",", hz, db);
        firstOut = false;
    }
    std::printf("}\n");
    return 0;
}
