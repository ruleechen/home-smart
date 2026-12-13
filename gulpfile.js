const cp = require("child_process");
const yargs = require("yargs");
const path = require("path");
const fse = require("fs-extra");
const del = require("del");
const ignore = require("ignore");

// dirs
const DIR_APPS = "apps";
const DIR_DATA = "data";
const DIR_VARIANT = "variant";
const DIR_DEFAULT = ".default";

// projs
const PROJ_HOME_VICTOR = "home-victor";
const PROJ_HOME_ESP8266 = "home-esp8266";

// argv
const {
  argv: {
    pioEnv,
    custom_app,
    custom_variant
  },
} = yargs
  .string("pioEnv")
  .string("custom_app")
  .string("custom_variant");
const appName = custom_app || pioEnv;
const variant = custom_variant || DIR_DEFAULT;

// paths
const PATH_DEPS = path.resolve(__dirname, ".pio/libdeps", pioEnv);
const PATH_PROJ = path.resolve(__dirname, DIR_APPS, appName);

const PATH_DATA = path.resolve(PATH_PROJ, DIR_DATA);
const PATH_DATA_WEB = path.resolve(PATH_PROJ, DIR_DATA, "web");
const PATH_MAIN = path.resolve(PATH_PROJ, "src/main.cpp");

console.log(`********************
*
* [env:${pioEnv}]
*
* app:     '${appName}'
* root:    '${PATH_PROJ}'
* main:    '${PATH_MAIN}'
* deps:    '${PATH_DEPS}'
* variant: '${variant}'
*
********************`);

// ignores
const FILE_GITIGNORE = ".gitignore";
const PATH_ROOT_IG = path.join(__dirname, FILE_GITIGNORE);
const ig = ignore();
ig.add(fse.readFileSync(PATH_ROOT_IG).toString());

function clean() {
  if (pioEnv === PROJ_HOME_ESP8266) {
    del.sync([PATH_DATA_WEB], { force: true });
  } else if (pioEnv !== PROJ_HOME_VICTOR) {
    del.sync([PATH_DATA], { force: true });
  }
}

function buildDeps() {
  if (fse.existsSync(PATH_DEPS)) {
    [PROJ_HOME_ESP8266, PROJ_HOME_VICTOR].forEach(proj => {
      // local path deps (e.g. "apps/home-victor") are installed by PlatformIO as
      // "<name>@src-<hash>", while registry libs keep the plain "<name>" folder,
      // so match both when looking for the library's data directory
      const libDataDirs = fse
        .readdirSync(PATH_DEPS)
        .filter(name => name === proj || name.startsWith(`${proj}@`))
        .map(name => path.resolve(PATH_DEPS, name, DIR_DATA))
        .filter(libDir => fse.existsSync(libDir));
      const refDataPath = path.relative(__dirname, PATH_DATA).split(path.sep).join("/");
      libDataDirs.forEach(libDir => {
        fse.copySync(libDir, PATH_DATA, {
          overwrite: true,
          filter: (src, dest) => {
            const relDest = path.relative(__dirname, dest).split(path.sep).join("/");
            return relDest === refDataPath || ig.ignores(relDest);
          },
        });
      });
    });
  }
}

function mergeVariant() {
  const variantPath = path.resolve(PATH_PROJ, DIR_VARIANT, variant);
  if (fse.pathExistsSync(variantPath)) {
    // merge configuration
    const variantDataPath = path.resolve(variantPath, DIR_DATA);
    if (fse.pathExistsSync(variantDataPath)) {
      fse.copySync(variantDataPath, PATH_DATA, {
        overwrite: true,
      });
    }
  }
}

async function buildFS() {
  if (pioEnv === PROJ_HOME_ESP8266) {
    cp.execSync(`yarn workspace ${pioEnv} build-web --buildEnv release`, {
      stdio: "inherit",
    });
  } else {
    clean();
    buildDeps();
    mergeVariant();
  }
}

exports.buildFS = buildFS;
