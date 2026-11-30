"""Shipping fallback evidence: real file hashes and adversarial runner metadata."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import unittest
import test_summarize_quality as existing


class RunnerEvidenceTests(unittest.TestCase):
    setUp = existing.BenchmarkGateTests.setUp
    write_group = existing.BenchmarkGateTests.write_group
    scenario = "Pax.Campaign.System64.v2"

    def write_shipping(self, scenario=None, seconds=30):
        scenario = scenario or self.scenario
        def prepare(data):
            data["domainFormatVersion"] = 3
            if "ResearchHome" in scenario:
                data.update(liveShips=4,focusedSystemShips=2,selectedShips=2,shipVisualAssemblies=4,
                            expandedCatalog=True,catalogHash="f"*64)
        self.write_group(scenario=scenario,seconds=seconds,edit=prepare)
        self.executable = self.directory/"Windows/PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe"
        self.executable.parent.mkdir(parents=True,exist_ok=True)
        self.executable.write_bytes(b"MZ fixture executable bytes; never executed")
        finish = datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(seconds=2)
        self.start = finish-datetime.timedelta(seconds=seconds+15)
        for index in range(1,4):
            stem = self.directory/f"run-{index}"
            stem.with_suffix(".log").unlink()
            self.save(index,dict(schema=1,kind="PowerShellScriptRunner",engineLog=False,
                callerScript=str(Path(__file__).parents[1]/"ci/benchmark_campaign.ps1"),
                runnerPid=1234,powershell="7.6.9",executable=str(self.executable),
                executableSha256=hashlib.sha256(self.executable.read_bytes()).hexdigest(),
                arguments=["/Game/Pax/Maps/Galaxy","-RenderOffscreen","-windowed","-ForceRes",
                    "-ResX=1920","-ResY=1080","-unattended",
                    "-PaxCampaignResearchHome" if "ResearchHome" in scenario else "-PaxCampaignBenchmark",
                    "-PaxCampaignBenchmarkWarmup=10",f"-PaxCampaignBenchmarkSeconds={seconds}",
                    f"-PaxCampaignBenchmarkOutput={stem}",f"-abslog={stem}.log"],
                startedUtc=self.start.isoformat(),finishedUtc=finish.isoformat(),completed=True,exitCode=0,failure=None))

    def path(self,index=2): return self.directory/f"run-{index}.PSScriptRunner.log"
    def save(self,index,record): self.path(index).write_text(json.dumps(record),encoding="utf8")
    def mutate(self,edit,index=2):
        record=json.loads(self.path(index).read_text(encoding="utf8"));edit(record);self.save(index,record)
    def read(self,scenario=None,seconds=30):
        return existing.read_group(self.directory,scenario or self.scenario,seconds)
    def rejected(self):
        with self.assertRaises((ValueError,FileNotFoundError)): self.read()

    def test_accepts_complete_shipping_proof_and_labels_it_truthfully(self):
        for scenario,seconds in ((self.scenario,30),(self.scenario,60),("Pax.Campaign.ResearchHome.v1",30)):
            self.write_shipping(scenario,seconds)
            try: group=self.read(scenario,seconds)
            except Exception as error: self.fail("Valid Shipping runner proof rejected: "+str(error))
            proof=[item for item in group["evidence"] if item["path"].endswith(".PSScriptRunner.log")]
            self.assertEqual(len(proof),3)
            self.assertTrue(all(item.get("kind")=="PowerShellScriptRunner" and item.get("engineLog") is False for item in proof))
            self.assertTrue(all(item["sha256"]==hashlib.sha256(Path(item["path"]).read_bytes()).hexdigest() for item in proof))
            self.assertFalse(any(item["path"].endswith("run-1.log") for item in group["evidence"]))

    def test_existing_engine_log_contract_remains_preferred(self):
        self.write_group()
        for index in range(1,4): self.path(index).write_text("invalid runner; irrelevant when UE log exists")
        group=existing.read_group(self.directory,existing.CAMPAIGN,30)
        logs=[item for item in group["evidence"] if item["path"].endswith(".log")]
        self.assertEqual(len(logs),3)
        self.assertTrue(all(item.get("kind")=="UnrealEngineLog" and item.get("engineLog") is True for item in logs))

    def test_rejects_missing_proof_and_nonshipping_executable(self):
        self.write_shipping();self.path(2).unlink();self.rejected()
        self.write_shipping()
        other=self.executable.with_name("Weather.exe");shutil.copyfile(self.executable,other)
        self.mutate(lambda record:record.update(executable=str(other)));self.rejected()

    def test_rejects_inexact_schema_completion_status_and_failure_fields(self):
        cases=[("schema",True),("schema",2),("kind","UnrealEngineLog"),("engineLog",True),("engineLog",0),
               ("completed",False),("completed",1),("exitCode",False),("exitCode",7),("failure","launch failed"),
               ("runnerPid",True),("runnerPid",0)]
        for key,value in cases:
            with self.subTest(key=key,value=value):
                self.write_shipping();self.mutate(lambda record:record.update({key:value}));self.rejected()

    def test_rejects_missing_changed_or_unhashed_executable(self):
        self.write_shipping();self.executable.unlink();self.rejected()
        self.write_shipping();self.executable.write_bytes(b"changed executable");self.rejected()
        for value in (None,"", "x"*64):
            self.write_shipping();self.mutate(lambda record:record.update(executableSha256=value));self.rejected()

    def test_rejects_naive_reversed_short_or_stale_artifact_windows(self):
        for edit in (lambda r:r.update(startedUtc="2026-11-17T00:00:00"),
                     lambda r:r.update(finishedUtc=r["startedUtc"]),
                     lambda r:r.update(startedUtc=r["finishedUtc"]),
                     lambda r:r.update(startedUtc=(datetime.datetime.fromisoformat(r["finishedUtc"])-datetime.timedelta(seconds=20)).isoformat())):
            self.write_shipping();self.mutate(edit);self.rejected()
        self.write_shipping()
        stale=(self.start-datetime.timedelta(seconds=30)).timestamp()
        os.utime(self.directory/"run-2.csv",(stale,stale));self.rejected()

    def test_rejects_wrong_duplicate_or_competing_scenario_and_run_arguments(self):
        edits=[lambda a:a.append("-PaxCampaignResearchHome"),lambda a:a.append("-PaxBenchmark"),
               lambda a:a.append("-paxcampaignbenchmarkseconds=30"),
               lambda a:a.append("-PaxCampaignBenchmarkOutput="+str(self.directory/"run-2")),
               lambda a:a.__setitem__(a.index("-PaxCampaignBenchmarkSeconds=30"),"-PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.__setitem__(a.index("-PaxCampaignBenchmarkWarmup=10"),"-PaxCampaignBenchmarkWarmup=0"),
               lambda a:a.__setitem__(0,"/Game/Pax/Demo/DemoRound"),lambda a:a.remove("-RenderOffscreen"),
               lambda a:a.__setitem__(a.index("-ResX=1920"),"-ResX=1280"),
               lambda a:a.__setitem__(-2,"-PaxCampaignBenchmarkOutput="+str(self.directory/"run-1")),
               lambda a:a.__setitem__(-1,"-abslog="+str(self.directory/"run-1.log"))]
        for edit in edits:
            with self.subTest(edit=edit):
                self.write_shipping();self.mutate(lambda record:edit(record["arguments"]));self.rejected()

    def test_rejects_unreal_slash_switch_bypasses_and_python_only_number_spellings(self):
        edits=[lambda a:a.insert(0,"/PaxBenchmark"),lambda a:a.insert(0,"/PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.insert(0,"PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.insert(0,"-unrelated=PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.insert(0,"-unrelated=-PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.insert(0,"--PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.insert(0,"-ExecCmds=PaxCampaignBenchmarkSeconds=60"),
               lambda a:a.__setitem__(a.index("-PaxCampaignBenchmarkSeconds=30"),"-PaxCampaignBenchmarkSeconds=3_0"),
               lambda a:a.__setitem__(a.index("-PaxCampaignBenchmarkWarmup=10"),"-PaxCampaignBenchmarkWarmup=1_0")]
        for edit in edits:
            with self.subTest(edit=edit):
                self.write_shipping();self.mutate(lambda record:edit(record["arguments"]));self.rejected()

    def test_rejects_duplicate_json_fields_even_when_last_value_looks_valid(self):
        self.write_shipping()
        path=self.path(2)
        path.write_text(path.read_text(encoding="utf8").replace('"completed": true','"completed": false, "completed": true'),encoding="utf8")
        self.rejected()

    def test_rejects_missing_required_fields_and_unstructured_arguments(self):
        for key in ("schema","failure","powershell","callerScript","arguments","startedUtc"):
            self.write_shipping();self.mutate(lambda record:record.pop(key));self.rejected()
        for value in (None,"-PaxCampaignBenchmark",[1],[""]):
            self.write_shipping();self.mutate(lambda record:record.update(arguments=value));self.rejected()

    def test_rejects_mixed_engine_and_shipping_process_evidence_within_group(self):
        self.write_shipping();(self.directory/"run-2.log").write_text("actual log path takes precedence")
        self.rejected()

    def test_unreal_switch_case_is_insensitive_without_accepting_duplicate_keys(self):
        self.write_shipping()
        for index in range(1,4):
            def lower_keys(record):
                record["arguments"]=[arg.partition("=")[0].lower()+("="+arg.partition("=")[2] if "=" in arg else "") if arg.startswith("-") else arg for arg in record["arguments"]]
            self.mutate(lower_keys,index)
        try: self.read()
        except Exception as error:self.fail("Valid case-insensitive Unreal switches rejected: "+str(error))

    def test_rejects_copied_run_proof_and_changed_executable_identity_in_group(self):
        self.write_shipping();self.path(2).write_bytes(self.path(1).read_bytes());self.rejected()
        self.write_shipping()
        other=self.directory/"another/PaxAeterna-Win64-Shipping.exe";other.parent.mkdir();shutil.copyfile(self.executable,other)
        self.mutate(lambda record:record.update(executable=str(other)));self.rejected()


if __name__=="__main__": unittest.main()
