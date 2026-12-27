//! wasi-threads IN OUT: has a program built for `wasm32-wasip1-threads` use waxos' threads.
//!
//! WASI's start a new instance, which waxos has no way to do. `waxos.thread_new` copies the one there is.
//! `memory.atomic.wait` becomes `waxos.thread_wait`. Globals aren't set back to their first values, as wasi-libc
//! sets those it has. See plans/pthreads/parallel.md in waxos.

use std::error::Error;
use wasm_encoder::reencode::{self, Reencode, utils};
use wasm_encoder::{
    CodeSection, ElementSection, ExportSection, FunctionSection, GlobalSection, ImportSection,
    Instruction, MemorySection, MemoryType, Module, SectionId, TypeSection,
};
use wasmparser::{ExternalKind, FunctionBody, Operator, Parser, Payload, TypeRef};

type Res<T> = Result<T, reencode::Error>;

/// funcs the shim imports from waxos, which take the place of `thread-spawn`
const NEW: u32 = 4;

/// What a module has, as numbers in it as it was
#[derive(Default)]
struct Has {
    types: u32,
    func_imports: u32,
    funcs: u32,
    globals: u32,
    elems: u32,
    spawn: Option<u32>,
    start: Option<u32>,
}

fn look(wasm: &[u8]) -> Result<Has, Box<dyn Error>> {
    let mut has = Has::default();
    for payload in Parser::new(0).parse_all(wasm) {
        match payload? {
            Payload::TypeSection(s) => {
                for group in s {
                    has.types += group?.types().len() as u32;
                }
            }
            Payload::ImportSection(s) => {
                for import in s.into_imports() {
                    let import = import?;
                    match import.ty {
                        TypeRef::Func(_) | TypeRef::FuncExact(_) => {
                            if (import.module, import.name) == ("wasi", "thread-spawn") {
                                has.spawn = Some(has.func_imports);
                            }
                            has.func_imports += 1;
                        }
                        TypeRef::Global(_) => has.globals += 1,
                        _ => {}
                    }
                }
            }
            Payload::FunctionSection(s) => has.funcs = s.count(),
            Payload::GlobalSection(s) => has.globals += s.count(),
            Payload::ElementSection(s) => has.elems = s.count(),
            Payload::ExportSection(s) => {
                for export in s {
                    let export = export?;
                    if export.name == "wasi_thread_start" && export.kind == ExternalKind::Func {
                        has.start = Some(export.index);
                    }
                }
            }
            _ => {}
        }
    }
    Ok(has)
}

/// Shim's parts, put after program's own
struct Shim<'a> {
    wasm: &'a [u8],
    /// numbers its funcs `spawn`, `wait32` & `wait64` have in it
    spawn: u32,
    wait32: u32,
    wait64: u32,
}

struct Adapt<'a> {
    has: Has,
    /// waxos gives none, so a memory it imports becomes its own
    memory: Option<MemoryType>,
    shim: Shim<'a>,
}

/// Renumbers what's in the shim
struct InShim<'a>(&'a Has);

impl Has {
    fn spawn(&self) -> u32 {
        self.spawn.unwrap()
    }
    /// 1 import became NEW ones, & those are last of all imports
    fn func(&self, f: u32, shim_spawn: u32) -> u32 {
        if f == self.spawn() {
            self.shim_func(shim_spawn)
        } else if f > self.spawn() && f < self.func_imports {
            f - 1
        } else if f < self.spawn() {
            f
        } else {
            f + NEW - 1
        }
    }
    fn shim_func(&self, f: u32) -> u32 {
        if f < NEW {
            self.func_imports - 1 + f
        } else if f == NEW {
            self.func(self.start.unwrap(), 0)
        } else {
            self.func_imports + self.funcs + NEW - 1 + (f - NEW - 1)
        }
    }
}

impl Reencode for InShim<'_> {
    type Error = std::convert::Infallible;
    fn function_index(&mut self, f: u32) -> Res<u32> {
        Ok(self.0.shim_func(f))
    }
    fn type_index(&mut self, t: u32) -> Res<u32> {
        Ok(self.0.types + t)
    }
    fn global_index(&mut self, g: u32) -> Res<u32> {
        Ok(self.0.globals + g)
    }
}

impl Adapt<'_> {
    fn shim(&self) -> impl Iterator<Item = Payload<'_>> {
        Parser::new(0)
            .parse_all(self.shim.wasm)
            .map(|p| p.expect("shim is valid"))
    }
}

impl Reencode for Adapt<'_> {
    type Error = std::convert::Infallible;

    fn function_index(&mut self, f: u32) -> Res<u32> {
        Ok(self.has.func(f, self.shim.spawn))
    }

    fn parse_type_section(
        &mut self,
        types: &mut TypeSection,
        s: wasmparser::TypeSectionReader<'_>,
    ) -> Res<()> {
        utils::parse_type_section(self, types, s)?;
        for p in self.shim() {
            if let Payload::TypeSection(s) = p {
                utils::parse_type_section(&mut InShim(&self.has), types, s)?;
            }
        }
        Ok(())
    }

    fn parse_import_section(
        &mut self,
        imports: &mut ImportSection,
        s: wasmparser::ImportSectionReader<'_>,
    ) -> Res<()> {
        for import in s.into_imports() {
            let import = import?;
            if let TypeRef::Memory(m) = import.ty {
                self.memory = Some(self.memory_type(m)?);
            } else if (import.module, import.name) != ("wasi", "thread-spawn") {
                self.parse_import(imports, import)?;
            }
        }
        for p in self.shim() {
            if let Payload::ImportSection(s) = p {
                for import in s.into_imports() {
                    let import = import?;
                    if import.module != "program" {
                        InShim(&self.has).parse_import(imports, import)?;
                    }
                }
            }
        }
        Ok(())
    }

    fn parse_function_section(
        &mut self,
        funcs: &mut FunctionSection,
        s: wasmparser::FunctionSectionReader<'_>,
    ) -> Res<()> {
        utils::parse_function_section(self, funcs, s)?;
        for p in self.shim() {
            if let Payload::FunctionSection(s) = p {
                utils::parse_function_section(&mut InShim(&self.has), funcs, s)?;
            }
        }
        Ok(())
    }

    fn parse_global_section(
        &mut self,
        globals: &mut GlobalSection,
        s: wasmparser::GlobalSectionReader<'_>,
    ) -> Res<()> {
        utils::parse_global_section(self, globals, s)?;
        for p in self.shim() {
            if let Payload::GlobalSection(s) = p {
                utils::parse_global_section(&mut InShim(&self.has), globals, s)?;
            }
        }
        Ok(())
    }

    // k1 & others need a func to be in an elem before ref.func can be used on it
    fn parse_element_section(
        &mut self,
        elems: &mut ElementSection,
        s: wasmparser::ElementSectionReader<'_>,
    ) -> Res<()> {
        utils::parse_element_section(self, elems, s)?;
        for p in self.shim() {
            if let Payload::ElementSection(s) = p {
                utils::parse_element_section(&mut InShim(&self.has), elems, s)?;
            }
        }
        Ok(())
    }

    fn parse_export_section(
        &mut self,
        exports: &mut ExportSection,
        s: wasmparser::ExportSectionReader<'_>,
    ) -> Res<()> {
        for export in s {
            let export = export?;
            if export.name != "wasi_thread_start" {
                self.parse_export(exports, export)?;
            }
        }
        Ok(())
    }

    fn parse_code_section(
        &mut self,
        code: &mut CodeSection,
        s: wasmparser::CodeSectionReader<'_>,
    ) -> Res<()> {
        utils::parse_code_section(self, code, s)?;
        for p in self.shim() {
            if let Payload::CodeSectionEntry(body) = p {
                utils::parse_function_body(&mut InShim(&self.has), code, body)?;
            }
        }
        Ok(())
    }

    fn parse_function_body(&mut self, code: &mut CodeSection, body: FunctionBody<'_>) -> Res<()> {
        let mut f = self.new_function_with_parsed_locals(&body)?;
        let mut ops = body.get_operators_reader()?;
        while !ops.eof() {
            let (offset, wait) = match ops.read()? {
                Operator::MemoryAtomicWait32 { memarg } => (memarg.offset, self.shim.wait32),
                Operator::MemoryAtomicWait64 { memarg } => (memarg.offset, self.shim.wait64),
                op => {
                    f.instruction(&self.instruction(op)?);
                    continue;
                }
            };
            f.instruction(&Instruction::I32Const(offset as u32 as i32));
            f.instruction(&Instruction::Call(self.has.shim_func(wait)));
        }
        code.function(&f);
        Ok(())
    }

    // debug info would have wrong places
    fn parse_custom_section(
        &mut self,
        _: &mut Module,
        _: wasmparser::CustomSectionReader<'_>,
    ) -> Res<()> {
        Ok(())
    }

    fn intersperse_section_hook(
        &mut self,
        module: &mut Module,
        after: Option<SectionId>,
        before: Option<SectionId>,
    ) -> Res<()> {
        let first =
            |s| rank(after) < rank(Some(s)) && (before.is_none() || rank(before) > rank(Some(s)));
        if first(SectionId::Memory)
            && let Some(memory) = self.memory.take()
        {
            let mut memories = MemorySection::new();
            memories.memory(memory);
            module.section(&memories);
        }
        // a program with no table has no elems
        if self.has.elems == 0 && first(SectionId::Element) {
            let mut elems = ElementSection::new();
            for p in self.shim() {
                if let Payload::ElementSection(s) = p {
                    utils::parse_element_section(&mut InShim(&self.has), &mut elems, s)?;
                }
            }
            module.section(&elems);
        }
        Ok(())
    }
}

/// where a section goes in a module. Most numbers are in order
fn rank(s: Option<SectionId>) -> u8 {
    match s {
        None => 0,
        Some(SectionId::Tag) => 2 * SectionId::Memory as u8 + 1,
        Some(SectionId::DataCount) => 2 * SectionId::Element as u8 + 1,
        Some(s) => 2 * s as u8,
    }
}

fn adapt(wasm: &[u8]) -> Result<Vec<u8>, Box<dyn Error>> {
    let has = look(wasm)?;
    if has.spawn.is_none() {
        return Ok(wasm.to_vec());
    }
    if has.start.is_none() {
        return Err("it imports thread-spawn, but has no wasi_thread_start".into());
    }
    let shim = wat::parse_str(include_str!("shim.wat"))?;
    let mut named = [0; 3];
    for p in Parser::new(0).parse_all(&shim) {
        if let Payload::ExportSection(s) = p? {
            for export in s {
                let export = export?;
                named[["spawn", "wait32", "wait64"]
                    .iter()
                    .position(|n| *n == export.name)
                    .unwrap()] = export.index;
            }
        }
    }
    let [spawn, wait32, wait64] = named;
    let mut module = Module::new();
    Adapt {
        has,
        memory: None,
        shim: Shim {
            wasm: &shim,
            spawn,
            wait32,
            wait64,
        },
    }
    .parse_core_module(&mut module, Parser::new(0), wasm)?;
    Ok(module.finish())
}

fn main() {
    let args: Vec<_> = std::env::args_os().collect();
    let [_, from, to] = &args[..] else {
        eprintln!("usage: wasi-threads IN OUT");
        std::process::exit(2);
    };
    let done = std::fs::read(from)
        .map_err(|e| e.into())
        .and_then(|wasm| adapt(&wasm))
        .and_then(|out| Ok(std::fs::write(to, out)?));
    if let Err(e) = done {
        eprintln!("wasi-threads: {}: {e}", from.display());
        std::process::exit(1);
    }
}
