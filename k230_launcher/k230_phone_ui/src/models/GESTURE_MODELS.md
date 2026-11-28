# Gesture model provenance

Number Gesture uses these two models from Canaan's K230 SDK `common` package:

- `hand_det.kmodel`: palm detector based on YOLOv5 with a MobileNetV2 backbone.
- `handkp_det.kmodel`: 21-point hand keypoint model used for rule-based static gesture classification.

The build installs the models from the SDK `common` package's
`kmodel/ai_poc/kmodel` directory. The current SDK source archive is
`kmodel_v2.10.0.tgz`.

Expected SHA256 values for the current model files are recorded by the build and
deployment logs. Do not replace these files with models of unknown origin.

- `hand_det.kmodel`: `1187045d6ee7c65821117624887ee2e3ba3ff065f8c42cd0074bc3826a59cd2a`
- `handkp_det.kmodel`: `de6ac6445d9b189bcf2c87fcc994ec8349b7b9784000ca9f731f50a2e3cdc890`
