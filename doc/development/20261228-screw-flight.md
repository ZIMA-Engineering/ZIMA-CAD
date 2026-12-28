# Screw flight generator

Activate an editable Body in a standalone Part and choose **Sheet Metal → Screw flight**. Specify formed inner and outer diameters A and B on the middle surface, axial pitch P per turn, normal thickness, hand and segment sweep up to 360°. Outputs use millimetres. Choose a new filename in the working folder.

Each OK creates one independent Part tab or writes a cutting DXF. Save each Part normally. An embedded B-rep represents the formed shape. A Flat with two arcs and two segments represents the physical blank. Reopen the command from either generated Part to recover its `FLIGHT_*` inputs. Generate a fresh blank after changing design inputs. The stored parameters are a recipe for this tool. Editing the imported solid, a Flat or a parameter does not update the other model. The ordinary sheet unbend command cannot infer this shape.

## Layout

For a complete turn, use `L(d) = hypot(π d, P)` and `w = (B - A)/2`. The retained sector angle in radians is `β = (L(B) - L(A))/w`. Its rationalized form `2π²(A+B)/(L(A)+L(B))` avoids subtraction loss. Set blank radii `r = L(A)/β` and `R = L(B)/β`. For a fraction f of a turn, retain angle `f β` and cut away `360° − f β × 180°/π`. This matches both helical edge lengths and preserves strip width before corrections. It cannot preserve every intermediate fibre of a helicoid.

For A = 85, B = 450, P = 300 mm and f = 1, the blank diameters are 140.475601 and 505.475601 mm. The cutout is 32.373112° and its outside chord is 140.909298 mm. See the [sector construction](https://www.krea.tr/marketing/insights/technical/screw-flight-flat-pattern/) and [flight layout](https://ruthensystems.com/guides/screw-flight-layout).

The two signed corrections apply to blank diameters. Custom angle overrides the calculated cutout. At 0° or with Single slit, the Flat uses two parallel edges separated by the measured kerf. The DXF contains two circles and a single radial centreline on `SLIT`. Do not compensate that line twice. A nonzero cutout produces two arcs and two radial lines. Machine compensation belongs in CAM. Use a trial piece to calibrate the material, forming method and tooling, especially with a single slit.

## Geometry checks

The formed skins follow the helicoid normal at ±half thickness. Radial interpolation and screw motion each target 1e-6 mm. The kernel sews six faces, checks the closed solid and names 26 faces, edges and vertices by incidence. Tests integrate the exact normal-coordinate volume separately, compare blank areas, check preserved native curves and solid identities, reopen and recalculate both hands, and count DXF paths. Forming strain, thinning and springback require manufacturing data.
