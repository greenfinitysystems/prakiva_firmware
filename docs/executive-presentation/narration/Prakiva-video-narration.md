# Prakiva - video narration for Clipchamp

Prepared 17 December 2026. Matches the current 18-slide executive briefing, plus a separate introduction and closing.

Audience: technology leaders, platform decision makers and engineering managers.
Tone: calm, confident and conversational. Suggested starting pace: 125 to 135 words per minute.
Approximate duration at 130 words per minute, including short segment gaps: 13 minutes 27 seconds. Actual text-to-speech duration will vary.

## Production notes (do not narrate)

- There are 20 numbered text files. Each contains only spoken narration, ready to paste into a separate speech clip.
- Use the introduction over a duplicate of slide 1, or a short title card. Use the closing over a duplicate of slide 14, or a final Prakiva logo card.
- Keep slides 1 through 18 in their existing order. Slide 14 intentionally transitions into the appendices and updates; the final farewell is in segment 19.
- Technical initials are spaced where helpful for speech: M Q T T, H T T P and E S P. Listen to a short test before generating the complete narration.
- Test the brand pronunciation. If needed, try a pronunciation-only spelling such as "Prah kee vah" in the speech tool; retain Prakiva on screen. Lua is pronounced "loo-ah".
- Let narration determine each image's duration. Add a small pause between slides rather than forcing every slide to the same length.
- Keep one voice and a consistent speaking style. If adding music, keep it well below speech. Review captions for brand names and technical terms.
- This is an adoption-oriented development briefing. It does not claim certified industrial suitability, measured commercial savings or completed MQTT hardware qualification.

The timing estimates below are planning aids, not exact generated audio durations.

## Introduction

Suggested duration: about 22 seconds.

Welcome to Prakiva. This presentation explores a practical question: how much infrastructure does a small automation system really need? We will look at a platform that brings local control, smartphone configuration, and engineering tools together, and consider where it could fit in your organisation.

## Slide 1 - Practical automation. On your terms.

Suggested duration: about 41 seconds.

Prakiva is built around a straightforward idea. A small automation system should be able to operate locally, with a controller and a smartphone, without depending on a mandatory cloud service or a separate application server.

The platform combines firmware, configuration, visualisation, scripting, and diagnostic tools into one working environment. Its purpose is to give engineering teams a reusable foundation, so they can focus on the behaviour of their product.

What you will see is an implemented development platform, ready for a focused technical evaluation.

## Slide 2 - The platform overhead around a small control task

Suggested duration: about 39 seconds.

The control requirement may be simple: monitor a condition, evaluate a rule, and operate an output. Yet delivering that system can involve much more than the control logic itself.

Teams may need to create device drivers, configuration screens, communication interfaces, operating dashboards, and troubleshooting tools. Those supporting pieces can become a substantial part of the engineering effort.

Prakiva brings these concerns into a shared platform. The opportunity is to reduce repeated infrastructure work while keeping product-specific engineering explicit and manageable.

## Slide 3 - One controller. One app.

Suggested duration: about 40 seconds.

At the centre is an E S P thirty-two controller running the automation model. It acquires information, evaluates policies, and operates the configured outputs.

The smartphone app provides the human interface: configuration, inspection, operation, and maintenance over the local network. Once configured, local automation does not require the phone to remain connected.

This is particularly useful for a self-contained installation. The system can continue its local work without internet access. External integrations remain optional dependencies of whichever automation model the designer chooses.

## Slide 4 - A complete human workflow

Suggested duration: about 41 seconds.

Prakiva is more than firmware with a settings screen. The app provides a continuous workflow, from adopting a controller to understanding how the configured system behaves.

A user can manage several controllers, configure measurements and actuator channels, create reusable resources, and inspect dependencies. The same environment provides diagnostics, debugging, and report generation.

For an engineering team, that continuity matters. Configuration and troubleshooting use the same vocabulary and the same declared model, helping the person responsible for the system follow it from setup through operation.

## Slide 5 - Separate information, decisions and actions

Suggested duration: about 42 seconds.

The automation model separates three responsibilities: information, decisions, and actions.

Sensors provide meaningful readings. Endpoints connect external information and commands. Functions calculate named values without changing the system. Events represent conditions or occurrences that other objects can share.

Actuator-channel policies determine the intended commands, while procedures coordinate sequences that may include waits and several outputs.

These objects can be combined and reused. A calculated value can feed another sensor or function, and one event can influence several channels. This makes the model easier to extend and inspect.

## Slide 6 - Keep decisions close to the process

Suggested duration: about 44 seconds.

Automation executes on the controller. At each configured control cycle, acquisition produces a completed process image, and policy evaluation uses that image.

This gives calculations and decisions a consistent local view of the available information. Functions cannot initiate another acquisition halfway through an evaluation. Procedures can wait and continue across cycles while yielding execution so the rest of the controller can keep working.

The practical benefit is local decision-making without a cloud round trip. When a model depends on remote information, freshness checks and fallback behaviour remain essential design choices.

## Slide 7 - Change the connection. Keep the automation model.

Suggested duration: about 41 seconds.

A useful automation model should not have to be rewritten every time a connection changes.

Prakiva separates connectivity from the logic that consumes information or sends commands. Approved hardware resources connect through drivers. H T T P endpoints exchange structured data with external services, and compatible Bluetooth Low Energy peers use the documented Prakiva interface.

Stable connection identifiers allow a device connection to be replaced while preserving endpoint references. The optional M Q T T addition, covered shortly, extends that same approach to broker-based messaging.

## Slide 8 - See why the system would act

Suggested duration: about 44 seconds.

Understanding a decision is just as important as configuring it.

Prakiva's debugger follows four explicit stages. Capture an input image. Inspect or change selected values and recompute the inputs. Evaluate policies. Then inspect the proposed outcomes and their dependencies.

Normal automatic control pauses during debugging, while existing physical outputs hold their state. Policy previews do not dispatch physical commands. Explicit acquisition or endpoint test actions remain separate operations.

This gives engineers a controlled way to investigate how an input leads to an outcome, before relying on that behaviour in operation.

## Slide 9 - Build different products on one platform foundation

Suggested duration: about 42 seconds.

The platform core and the product definition have separate responsibilities.

The shared core provides acquisition, scheduling, scripting, communication, storage, and operational services. A product supplies its hardware declarations, selected drivers, custom implementations, native procedures, and release identity.

The app discovers the capabilities advertised by that product, instead of requiring a separate application for every variation.

For a team developing several related products, this provides a clear extension boundary. Product-specific work stays in its designated workspace, while improvements to the shared foundation can support more than one product.

## Slide 10 - Choose a problem with a clear local boundary

Suggested duration: about 42 seconds.

The best starting point is a useful problem with a clear boundary.

Candidate applications include environmental control, engineering test rigs, and small connected equipment. These systems often need a combination of measurements, schedules, calculated values, and coordinated outputs.

A suitable pilot has observable inputs, limited outputs, defined failure behaviour, and an accountable operator. The sensors, electrical design, and operating limits must still be appropriate for the application.

These examples suggest where to evaluate Prakiva. They are not claims of certified industrial suitability or proven customer deployments.

## Slide 11 - Designed for more than the first demo

Suggested duration: about 40 seconds.

A working demonstration is only the beginning of an operational system.

Prakiva includes controller ownership, authenticated sessions, and optional smartphone biometrics. Diagnostics expose controller resources, timing, startup information, and available alerts. Reports provide records of system condition and configuration.

Firmware updates use signed packages, product compatibility checks, and trial and rollback mechanisms.

Together, these features support disciplined maintenance. They give an engineering team more of the surrounding operational workflow, while product security, physical installation, key management, and recovery behaviour still require deliberate review.

## Slide 12 - Start with a pilot that produces evidence

Suggested duration: about 44 seconds.

The proposed adoption path is intentionally focused.

First, validate the model on the bench and confirm that it produces the intended outputs. Next, observe supervised operation under realistic workload, connectivity loss, and restart conditions.

Then assess the evidence: how much effort configuration required, whether behaviour was repeatable, how clearly faults could be diagnosed, and what the intended operator understood.

The purpose of the pilot is not simply to demonstrate features. It is to establish whether the platform fits a real application, and identify the remaining engineering work before a wider deployment.

## Slide 13 - Readiness without overclaiming

Suggested duration: about 42 seconds.

Prakiva now provides a substantial working foundation: an integrated app and firmware workflow, local policies, scripting, connectivity, debugging, reports, and signed updates.

That is an important development milestone. It does not, by itself, establish production qualification for every application.

The evaluating team should verify hardware behaviour, realistic loads, network recovery, memory margins, and long-duration operation. Security, licensing, and support arrangements also belong in the adoption decision.

The appropriate next step is to build confidence through evidence, rather than treat feature completeness as a substitute for deployment validation.

## Slide 14 - Prove one useful system

Suggested duration: about 37 seconds.

The proposal is simple: select one useful automation problem and evaluate it with a small, accountable team.

Create a working model. Walk the intended operator through its configuration and behaviour. Record what worked, what needed clarification, and which limits remain.

That produces a proportionate basis for deciding how far to take the platform.

Before the closing summary, the remaining slides provide a capability snapshot, clarify adoption boundaries, and introduce the latest connectivity and engineering-workflow improvements.

## Slide 15 - What the current platform includes

Suggested duration: about 44 seconds.

This snapshot brings the platform's main capabilities together.

Local control includes measurements, curves, manual operation, and event-driven policies. Reusable logic includes read-only calculations and cooperative procedures. Connectivity includes approved local hardware, H T T P, compatible Bluetooth peers, and optional M Q T T brokers.

The app provides configuration, several dashboard views, inspection, and maintenance tools. Product-specific extensions and signed updates support the development lifecycle.

The strength is the combination: the same declared objects support configuration, operation, dependency views, and diagnosis, rather than appearing as unrelated features in separate tools.

## Slide 16 - Keep the next decision grounded

Suggested duration: about 40 seconds.

A platform evaluation should make its boundaries clear.

Which hardware and outputs must be qualified? What should happen when a connection or sensor fails? Which external services are compatible, and which require integration work?

There must also be clear ownership of signing keys, distribution terms, maintenance, and support.

Prakiva does not currently claim central fleet management, a locked deployment-only build, or safety certification. Keeping those boundaries explicit helps a team select a suitable application and plan the additional work with realistic expectations.

## Slide 17 - Connect infrastructure. Keep decisions local.

Suggested duration: about 48 seconds.

The latest connectivity addition is optional native M Q T T support.

An incoming endpoint subscribes to a broker topic and caches validated information. An outgoing endpoint publishes structured arguments. Existing sensors, functions, events, and policies continue using the same model.

A broker can run on the local network, so internet or cloud access is not required. M Q T T integration does require that broker.

The first implementation uses best-effort delivery, verified encrypted connections when configured, and no offline command replay. Feedback is still needed to confirm physical results. Real broker and connection testing remains part of commissioning.

## Slide 18 - Make a small system easier to engineer

Suggested duration: about 43 seconds.

Recent app improvements focus on making the whole system easier to understand.

Guided workflows help users create common configurations. Lua completion, syntax colouring, and reference assistance reduce repetitive scripting work.

The physical hardware schematic complements the logical dependency graph, showing declared connections and available pin numbers. The guided debugger helps trace captured inputs through calculated values to policy outcomes.

Developers can also choose which drivers and optional transports are compiled into each product.

Together, these improvements connect creation, understanding, and diagnosis, while keeping the automation model explicit and local.

## Closing

Suggested duration: about 31 seconds.

Prakiva's proposition is a complete local automation workflow on a small controller, supported by a smartphone app and an extensible product architecture.

For a self-contained system, that offers a practical foundation to evaluate: configure locally, inspect behaviour, and retain control over deployment dependencies.

The next step is one useful pilot, with clear acceptance criteria and measured results.

Thank you for your time.
