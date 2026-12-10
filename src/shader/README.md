# How does shader pipeline works

Our shader pipeline works like this:

1. RDNA2 Decoder (using AMD XML / LLVM encodings)
        ↓
2. Custom SSA IR (with EXEC mask awareness)
        ↓
3. Control-flow reconstruction + wave op lowering
        ↓
4. Resource binding translation (Xbox → D3D12)
        ↓
5. DXIL emitter (or HLSL emitter + DXC)


If somethings wrong, Please:

1. Fix the problem
2. I notice it and put it in `dev/DEVPLZADD.md`
