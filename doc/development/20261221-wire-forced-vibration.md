# Forced vibration of trusses and frames

Open [Arch-Bridge.prtz](../../www/0300-documentation/work-examples/07-ARCH-BRIDGE/Arch-Bridge.prtz), activate **3D frame 1** in FEM and choose **Forced vibration**. The command appears when the study has nodal forces. A static calculation is optional.

- **In phase** multiplies all authored nodal force vectors by the same cosine. **Opposite phase along Z** reverses the vectors above the midpoint of the loaded Z range. The two rows of deck joints then see opposite vertical loads. X and Y use the same grouping rule where the loaded coordinates permit a split.
- Choose the percentage of each force, the uniform density and the modal damping ratio. Click the frequency response graph, enter a frequency or use **Peak** for the largest sampled and refined response in the available band. A different force pattern can move that maximum to a different mode.
- The graph reports the largest resultant amplitude among authored joints. The color bar includes intermediate stations along members, so its maximum can exceed the joint value. The display scale affects motion only. At zero frequency the view shows static deflection and disables playback and video export.
- The slider selects phase. One display cycle defaults to two seconds. **Save video** records one cycle. **OK** keeps settings for the unchanged active study. **Cancel** discards the draft and restores the camera. The static result, model data and Undo history remain independent of playback.

## Calculation

The [free vibration model](20261221-wire-natural-modes.md) supplies mass-normalized modes and a sparse factorization of the restrained stiffness matrix. For a force vector F and circular frequency ω, the complex displacement is approximated by

```text
u = K⁻¹ F + Σ φⱼ (φⱼᵀ F / ωⱼ²) [1 / (1 − rⱼ² + 2 i ζ rⱼ) − 1]
rⱼ = ω / ωⱼ
```

This keeps the static flexibility of omitted modes. At zero frequency the correction vanishes exactly. For context on modal truncation see [Altair's frequency response analysis notes](https://help.altair.com/2024/hwsolvers/os/topics/solvers/os/analysis_frequency_response_c.htm). Here the static term is evaluated directly for each spatial force pattern. Changing the density rescales the frequency axis. Changing the load percentage rescales the ordinates. Damping changes require a new sweep. None of these adjustments refactor the stiffness matrix.

For u(t) = a cos(ωt) + b sin(ωt), the largest displacement over a cycle is the largest singular value of the two-column matrix [a b]. This handles elliptical orbits. The sweep adds damping-dependent samples around each mode and refines local maxima. A truncated basis retains 24 modes and ends the sweep at 55% of the highest retained frequency. A complete basis extends to 150%. These bounds do not guarantee accuracy for every geometry. The model describes linear steady harmonic response with one common positive damping ratio. It excludes transients, prestress, applied moments, thermal loading and added masses.

## Windows verification

The 12 m bridge uses 24 joints, 52 members, 292 analysis nodes and 1,742 free degrees of freedom. Ten vertical forces have amplitudes of 100 N each, corresponding to 1% of the first study. The example uses 7,850 kg/m³ and 2% damping. An independent SI implementation assembled beam matrices with four-point Gaussian integration for mass and solved the full dense generalized eigenproblem using SciPy. It used the same mesh and physical assumptions.

| Excitation | Retained modes, Hz | Joint amplitude, mm | Full basis, Hz | Joint amplitude, mm |
|---|---:|---:|---:|---:|
| In phase, bending | 24.095890 | 0.341165 | 24.095738 | 0.341180 |
| Opposite across Z, sway | 9.295679 | 0.301676 | 9.295679 | 0.301676 |
| Opposite across Z, twist | 29.549305 | 0.241868 | 29.548995 | 0.241892 |

The in-phase response at 5 Hz was 0.014034 mm. The [22-second gallery video](../../www/0250-videos/media/arch-bridge-resonance.mp4) repeats four native 60-frame cycles at 30 fps. It uses a fixed magnification of 2,100 and a two-second display period for each case. The frequency curves, labels and force phase markers were added during editing. These are illustrative load cases, without validation against a physical bridge.

- `zima_cpp_truss_storage_tests` covers an analytic axial oscillator at three damping ratios, phase, elliptical orbits, constrained loads and rejected inputs. `zima_cpp_arch_bridge_example` checks the static limits, both main peaks and the higher frequency band.
- `zima_cpp_wire_fem_ui_contract` exercises both players, frequency selection, playback, export, settings, study invalidation and restoration of the static view. One Windows release run took 260 ms to open the harmonic player and 983 ms for 30 seeks. The four exported cycles each decoded to 60 frames. Gallery media decoded to 660 frames.
- Windows UI runs covered cs, en, de, fr, it, pl and ru, including live theme changes. The Wankel graph and mechanism player checks also passed. Linux and macOS execution remain unverified.
