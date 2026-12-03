import fs from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import assert from "node:assert/strict";
import { fileURLToPath } from "node:url";

const directory = path.dirname(fileURLToPath(import.meta.url));
const digest = (bytes) => crypto.createHash("sha256").update(bytes).digest("hex");
let output;
let descriptor;
let created = false;
try {
  const manifest = JSON.parse(fs.readFileSync(path.join(directory, "parts.json"), "utf8"));
  assert.equal(manifest.format, "git-transfer-split-zip");
  assert.equal(manifest.version, 1);
  assert.equal(manifest.output, "transfer.zip");
  assert.ok(Number.isSafeInteger(manifest.byteLength) && manifest.byteLength > 0);
  assert.match(manifest.sha256, /^[a-f0-9]{64}$/);
  assert.ok(Array.isArray(manifest.parts) && manifest.parts.length > 0);
  assert.equal(manifest.parts.reduce((total, part) => total + part.byteLength, 0), manifest.byteLength);
  for (const [index, part] of manifest.parts.entries()) {
    assert.equal(part.name, "transfer.zip.part" + String(index + 1).padStart(3, "0"));
    assert.ok(Number.isSafeInteger(part.byteLength) && part.byteLength > 0 && part.byteLength <= 24000000);
    assert.match(part.sha256, /^[a-f0-9]{64}$/);
    const bytes = fs.readFileSync(path.join(directory, part.name));
    assert.equal(bytes.length, part.byteLength, "分片大小错误: " + part.name);
    assert.equal(digest(bytes), part.sha256, "分片损坏: " + part.name);
  }
  output = path.join(directory, manifest.output);
  descriptor = fs.openSync(output, "wx");
  created = true;
  const hash = crypto.createHash("sha256");
  let total = 0;
  for (const part of manifest.parts) {
    const bytes = fs.readFileSync(path.join(directory, part.name));
    assert.equal(bytes.length, part.byteLength);
    assert.equal(digest(bytes), part.sha256, "分片在合并中改变: " + part.name);
    let offset = 0;
    while (offset < bytes.length) offset += fs.writeSync(descriptor, bytes, offset, bytes.length - offset);
    hash.update(bytes);
    total += bytes.length;
  }
  fs.closeSync(descriptor);
  descriptor = undefined;
  assert.equal(total, manifest.byteLength);
  assert.equal(hash.digest("hex"), manifest.sha256, "合并ZIP校验失败");
  console.log(JSON.stringify({ merged: true, verified: true, output, byteLength: total, sha256: manifest.sha256, baseCommit: manifest.baseCommit }, null, 2));
} catch (error) {
  if (descriptor !== undefined) fs.closeSync(descriptor);
  if (created) fs.unlinkSync(output);
  console.error("合并失败: " + error.message + "；不会覆盖已有 transfer.zip。");
  process.exitCode = 1;
}
